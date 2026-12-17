#ifndef WFRAC_TEST_ATTEMPT_COORDINATOR_HPP
#define WFRAC_TEST_ATTEMPT_COORDINATOR_HPP

#include "deadline_budget.hpp"
#include "owner_lifecycle.hpp"
#include "terminal_result.hpp"

namespace wfrac_test {

// Coordinates synthetic observations. No SDK resource or clock is owned here.
class AttemptCoordinator {
public:
  using Error = TerminalResult::Error;
  using Response = TerminalResult::Response;

  AttemptCoordinator(DeadlineBudget& budget, OwnerLifecycle& owner, TerminalResult& result)
      : budget_(budget), owner_(owner), result_(result) {}

  bool decide(Error error, Response response, bool established) {
    if (result_.decided() || !owner_.terminal()) return false;
    return result_.decide(error, response, established);
  }
  bool checkpoint(std::int64_t now) {
    if (result_.decided()) return false;
    if (budget_.remaining(now) != 0) return true;
    const auto state = budget_.state();
    const auto error = state == DeadlineBudget::State::expired ? Error::timeout :
                       state == DeadlineBudget::State::invalid_start ? Error::invalid_argument :
                       Error::io_failure;
    decide(error, {}, false);
    return false;
  }
  bool begin_cleanup(unsigned in_flight) { return owner_.begin_stop(in_flight); }
  bool observe_close(CloseObservation observation) { return owner_.observe_close(observation); }
  bool release() { return owner_.release(); }
  void finalize(Cleanup cleanup) {
    // A late cleanup may retire the owner; it cannot revise the finalized result.
    if (result_.finalized()) return;
    if (cleanup == Cleanup::acknowledged && !owner_.may_start_next()) {
      cleanup = Cleanup::unknown;
    }
    result_.finalize(cleanup);
  }
  bool may_start_next() const { return owner_.may_start_next(); }

private:
  DeadlineBudget& budget_;
  OwnerLifecycle& owner_;
  TerminalResult& result_;
};

} // namespace wfrac_test
#endif
