#pragma once

#include <array>
#include <algorithm>
#include <cstring>
#include <limits>
#include <optional>
#include <type_traits>

#include "backend_cleanup_evidence.hpp"
#include "wfrac_transport/attempt_coordinator.hpp"

namespace wfrac_transport::espidf {

// One fixed slot. Tokens require a live slot context and serialized calls;
// they do not establish callback pointer lifetime or physical quiescence.
template <std::size_t Capacity,
          std::uint64_t MaxGeneration = std::numeric_limits<std::uint64_t>::max()>
class PrivateAttemptStorage {
  static_assert(Capacity > 0 && MaxGeneration > 0);
public:
  using Token = std::uint64_t;
  // Bind the evidence before any backend observation is recorded. Copies
  // retain their original slot and generation; there is no rebinding API.
  class CleanupEvidence {
  public:
    bool record_close(BackendCloseResult result) { return backend_.record_close(result); }
    void observe_retirement() { backend_.retirement_observed = true; }
    void set_callbacks(bool pending, bool in_flight) {
      backend_.callback_pending = pending;
      backend_.callback_in_flight = in_flight;
    }
    std::optional<CloseObservation> observation() const { return backend_.observation(); }

  private:
    friend class PrivateAttemptStorage;
    CleanupEvidence(const PrivateAttemptStorage* slot, Token generation)
        : slot_(slot), generation_(generation) {}
    const PrivateAttemptStorage* const slot_;
    const Token generation_;
    BackendCleanupEvidence backend_;
  };

  PrivateAttemptStorage() = default;
  PrivateAttemptStorage(const PrivateAttemptStorage&) = delete;
  PrivateAttemptStorage& operator=(const PrivateAttemptStorage&) = delete;
  PrivateAttemptStorage(PrivateAttemptStorage&&) = delete;
  PrivateAttemptStorage& operator=(PrivateAttemptStorage&&) = delete;

  std::optional<Token> start(std::size_t caller_capacity, std::int64_t now,
                             std::int64_t duration) {
    if (generation_ == MaxGeneration ||
        (attempt_ && (!attempt_->coordinator.may_start_next() ||
                      !attempt_->result.finalized() || !disposed_))) return std::nullopt;
    attempt_.emplace(now, duration);
    limit_ = std::min(Capacity, caller_capacity);
    written_ = 0;
    collection_error_ = TransportError::none;
    disposed_ = false;
    return ++generation_;
  }

  bool collect(Token token, ByteView bytes) {
    if (!matches(token) || attempt_->operation_in_progress || !attempt_->owner.callback_allowed() ||
        collection_error_ != TransportError::none) return false;
    if (bytes.size && !bytes.data) {
      collection_error_ = TransportError::io_failure;
      return false;
    }
    if (bytes.size > limit_ - written_) {
      collection_error_ = TransportError::response_too_large;
      return false;
    }
    if (bytes.size) std::memcpy(bytes_.data() + written_, bytes.data, bytes.size);
    written_ += bytes.size;
    return true;
  }

  bool complete(Token token, std::int64_t now, TransportError error,
                int status, bool established) {
    if (!matches(token) || attempt_->operation_in_progress || !attempt_->coordinator.checkpoint(now)) return false;
    if (error == TransportError::none && collection_error_ != TransportError::none)
      error = collection_error_;
    return attempt_->coordinator.decide(error, {status, written_}, established);
  }

  // Caller supplies samples from the same monotonic clock. Results must be
  // accepted only after end_operation succeeds with a fresh post-call sample.
  std::optional<int> begin_operation(Token token, std::int64_t now) {
    if (!matches(token) || attempt_->operation_in_progress || attempt_->result.decided())
      return std::nullopt;
    if (!attempt_->coordinator.checkpoint(now)) return std::nullopt;
    const auto timeout = attempt_->budget.wait_timeout(now);
    if (!timeout) return std::nullopt;
    attempt_->operation_in_progress = true;
    return timeout;
  }
  bool end_operation(Token token, std::int64_t now) {
    if (!matches(token) || !attempt_->operation_in_progress || attempt_->result.decided())
      return false;
    attempt_->operation_in_progress = false;
    return attempt_->coordinator.checkpoint(now);
  }

  // Clock and backend are synchronous, non-reentrant and non-throwing.
  // The returned value is unavailable until the fresh post-call checkpoint.
  template <typename Clock, typename Backend>
  auto synchronous_operation(Token token, Clock& clock, Backend& backend)
      -> std::optional<decltype(backend(1))> {
    static_assert(noexcept(clock()) && noexcept(backend(1)),
                  "synchronous clock and backend must not throw");
    const auto timeout = begin_operation(token, clock());
    if (!timeout) return std::nullopt;
    auto value = backend(*timeout);
    const auto after = clock();
    if (!end_operation(token, after)) return std::nullopt;
    return value;
  }

  std::optional<CleanupEvidence> cleanup_evidence(Token token) const {
    if (!matches(token)) return std::nullopt;
    return CleanupEvidence(this, token);
  }
  bool begin_cleanup(Token token, const CleanupEvidence& evidence) {
    return matches_evidence(token, evidence) && attempt_->coordinator.begin_cleanup(
        evidence.backend_.callback_pending || evidence.backend_.callback_in_flight ||
        attempt_->operation_in_progress ? 1U : 0U);
  }
  bool observe_close(Token token, const CleanupEvidence& evidence) {
    if (!matches_evidence(token, evidence)) return false;
    const auto observation = evidence.observation();
    return observation && attempt_->coordinator.observe_close(*observation);
  }
  bool release(Token token) {
    return matches(token) && attempt_->coordinator.release();
  }
  bool finalize(Token token, Cleanup cleanup) {
    if (!matches(token) || !attempt_->result.decided()) return false;
    attempt_->coordinator.finalize(cleanup);
    return true;
  }

  // Caller pointers exist only during this synchronous operation. A failed
  // destination validation writes nothing and leaves abandonment available.
  bool publish(Token token, MutableByteView destination, TransportResponse& response) {
    if (!matches(token) || disposed_ || !attempt_->result.finalized() ||
        !attempt_->coordinator.may_start_next() || !attempt_->result.scheme_evidence()) return false;
    const auto publication = attempt_->result.publication();
    if (publication.body_size > written_ || publication.body_size > destination.size ||
        (publication.body_size && !destination.data)) return false;
    if (publication.body_size)
      std::memcpy(destination.data, bytes_.data(), publication.body_size);
    response = publication;
    disposed_ = true;
    return true;
  }
  bool abandon(Token token) {
    if (!matches(token) || disposed_ || !attempt_->result.finalized()) return false;
    disposed_ = true;
    return true;
  }
  // Borrowed read-only view, valid only until the next successful start.
  const TerminalResult* result(Token token) const {
    return matches(token) ? &attempt_->result : nullptr;
  }

private:
  struct Attempt {
    DeadlineBudget budget;
    OwnerLifecycle owner;
    TerminalResult result;
    AttemptCoordinator coordinator;
    bool operation_in_progress = false;
    Attempt(std::int64_t now, std::int64_t duration)
        : budget(now, duration), coordinator(budget, owner, result) {}
  };
  bool matches(Token token) const { return attempt_.has_value() && token == generation_; }
  bool matches_evidence(Token token, const CleanupEvidence& evidence) const {
    return matches(token) && evidence.slot_ == this && evidence.generation_ == token;
  }
  std::optional<Attempt> attempt_;
  std::array<std::uint8_t, Capacity> bytes_{};
  Token generation_ = 0;
  std::size_t limit_ = 0;
  std::size_t written_ = 0;
  TransportError collection_error_ = TransportError::none;
  bool disposed_ = false;
};

} // namespace wfrac_transport::espidf
