#ifndef WFRAC_TRANSPORT_TERMINAL_RESULT_HPP
#define WFRAC_TRANSPORT_TERMINAL_RESULT_HPP

#include <optional>

#include "wfrac_transport/transport.hpp"

namespace wfrac_transport {

enum class Cleanup { acknowledged, failed, unknown };

// The caller checks the budget and framing before proposing a result. Capture
// that decision once, then publish only after a separate cleanup observation.
class TerminalResult {
public:
  using Error = wfrac_transport::TransportError;
  using Response = wfrac_transport::TransportResponse;

  bool decide(Error error, Response response, bool established);

  void finalize(Cleanup cleanup);

  bool decided() const;
  bool finalized() const;
  Error error() const;
  Response publication() const;
  std::optional<Error> scheme_evidence() const;

private:
  bool decided_ = false;
  bool finalized_ = false;
  bool established_ = false;
  Error error_ = Error::none;
  Response candidate_{};
  Response publication_{};
  std::optional<Error> evidence_;
};

} // namespace wfrac_transport

#endif
