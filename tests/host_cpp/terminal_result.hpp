#ifndef WFRAC_TEST_TERMINAL_RESULT_HPP
#define WFRAC_TEST_TERMINAL_RESULT_HPP

#include <optional>

#include "wfrac_transport/transport.hpp"

namespace wfrac_test {

enum class Cleanup { acknowledged, failed, unknown };

// The caller checks the budget and framing before proposing a result. Capture
// that decision once, then publish only after a separate cleanup observation.
class TerminalResult {
public:
  using Error = wfrac_transport::TransportError;
  using Response = wfrac_transport::TransportResponse;

  bool decide(Error error, Response response, bool established) {
    if (decided_) return false;
    decided_ = true;
    error_ = error;
    candidate_ = response;
    established_ = established;
    return true;
  }

  void finalize(Cleanup cleanup) {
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

  bool decided() const { return decided_; }
  bool finalized() const { return finalized_; }
  Error error() const { return error_; }
  Response publication() const { return publication_; }
  std::optional<Error> scheme_evidence() const { return evidence_; }

private:
  bool decided_ = false;
  bool finalized_ = false;
  bool established_ = false;
  Error error_ = Error::none;
  Response candidate_{};
  Response publication_{};
  std::optional<Error> evidence_;
};

} // namespace wfrac_test

#endif
