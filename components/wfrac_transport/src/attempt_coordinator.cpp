#include "wfrac_transport/attempt_coordinator.hpp"

#include <limits>

namespace wfrac_transport {

DeadlineBudget::DeadlineBudget(std::int64_t start, std::int64_t duration) : last_(start) {
  if (start < 0 || duration <= 0 ||
      start > std::numeric_limits<std::int64_t>::max() - duration) {
    state_ = State::invalid_start;
  } else {
    end_ = start + duration;
  }
}

DeadlineBudget::State DeadlineBudget::state() const { return state_; }

std::int64_t DeadlineBudget::remaining(std::int64_t now) {
  if (state_ != State::active) return 0;
  if (now < last_) {
    state_ = State::clock_fault;
    return 0;
  }
  last_ = now;
  if (now >= end_) {
    state_ = State::expired;
    return 0;
  }
  return end_ - now;
}

std::optional<int> DeadlineBudget::wait_timeout(std::int64_t now) {
  const auto left = remaining(now);
  if (left == 0) return std::nullopt;
  constexpr auto max_wait = std::numeric_limits<int>::max();
  return left > max_wait ? max_wait : static_cast<int>(left);
}

bool TerminalResult::decide(Error error, Response response, bool established) {
  if (decided_) return false;
  decided_ = true;
  error_ = error;
  candidate_ = response;
  established_ = established;
  return true;
}

void TerminalResult::finalize(Cleanup cleanup) {
  if (!decided_ || finalized_) return;
  finalized_ = true;
  if (error_ == Error::none) {
    if (cleanup != Cleanup::acknowledged || !established_ || candidate_.http_status <= 0) {
      error_ = Error::io_failure;
    } else {
      publication_ = candidate_;
      evidence_ = Error::none;
    }
  } else if (error_ == Error::response_too_large &&
             cleanup == Cleanup::acknowledged && established_ && candidate_.http_status > 0) {
    publication_ = {candidate_.http_status, 0};
    evidence_ = Error::response_too_large;
  }
}

bool TerminalResult::decided() const { return decided_; }

bool TerminalResult::finalized() const { return finalized_; }

TerminalResult::Error TerminalResult::error() const { return error_; }

TerminalResult::Response TerminalResult::publication() const { return publication_; }

std::optional<TerminalResult::Error> TerminalResult::scheme_evidence() const { return evidence_; }

Life OwnerLifecycle::state() const { return state_; }

bool OwnerLifecycle::terminal() {
  if (state_ != Life::active) return false;
  state_ = Life::terminal_decided;
  return true;
}

bool OwnerLifecycle::callback_allowed() const { return state_ == Life::active; }

bool OwnerLifecycle::begin_stop(unsigned in_flight) {
  if (state_ != Life::terminal_decided && state_ != Life::stopping) return false;
  state_ = Life::stopping;
  if (in_flight != 0 || close_attempted_ || close_admitted_) return false;
  close_admitted_ = true;
  return true;
}

bool OwnerLifecycle::observe_close(CloseObservation observation) {
  if (state_ != Life::stopping || !close_admitted_ || close_attempted_) return false;
  close_admitted_ = false;
  close_attempted_ = true;
  if (observation != CloseObservation::acknowledged) return false;
  state_ = Life::quiescent;
  return true;
}

bool OwnerLifecycle::release() {
  if (state_ != Life::quiescent) return false;
  state_ = Life::released;
  return true;
}

bool OwnerLifecycle::may_start_next() const { return state_ == Life::released; }

AttemptCoordinator::AttemptCoordinator(DeadlineBudget& budget, OwnerLifecycle& owner, TerminalResult& result)
    : budget_(budget), owner_(owner), result_(result) {}

bool AttemptCoordinator::decide(Error error, Response response, bool established) {
  if (result_.decided() || !owner_.terminal()) return false;
  return result_.decide(error, response, established);
}

bool AttemptCoordinator::checkpoint(std::int64_t now) {
  if (result_.decided()) return false;
  if (budget_.remaining(now) != 0) return true;
  const auto state = budget_.state();
  const auto error = state == DeadlineBudget::State::expired ? Error::timeout :
                     state == DeadlineBudget::State::invalid_start ? Error::invalid_argument :
                     Error::io_failure;
  decide(error, {}, false);
  return false;
}

bool AttemptCoordinator::begin_cleanup(unsigned in_flight) { return owner_.begin_stop(in_flight); }

bool AttemptCoordinator::observe_close(CloseObservation observation) { return owner_.observe_close(observation); }

bool AttemptCoordinator::release() { return owner_.release(); }

void AttemptCoordinator::finalize(Cleanup cleanup) {
  // A late cleanup may retire the owner without revising the finalized result.
  if (result_.finalized()) return;
  if (cleanup == Cleanup::acknowledged && !owner_.may_start_next()) {
    cleanup = Cleanup::unknown;
  }
  result_.finalize(cleanup);
}

bool AttemptCoordinator::may_start_next() const { return owner_.may_start_next(); }

} // namespace wfrac_transport
