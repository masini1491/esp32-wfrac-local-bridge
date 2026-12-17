#ifndef WFRAC_TEST_OWNER_LIFECYCLE_HPP
#define WFRAC_TEST_OWNER_LIFECYCLE_HPP

namespace wfrac_test {

enum class Life { active, terminal_decided, stopping, quiescent, released };
enum class CloseObservation { acknowledged, failed, unknown };

// Test-only state model. Observations are supplied by the fixture.
class OwnerLifecycle {
public:
  Life state() const { return state_; }

  bool terminal() {
    if (state_ != Life::active) return false;
    state_ = Life::terminal_decided;
    return true;
  }
  bool callback_allowed() const { return state_ == Life::active; }
  bool begin_stop(unsigned in_flight) {
    if (state_ != Life::terminal_decided && state_ != Life::stopping) return false;
    state_ = Life::stopping;
    if (in_flight != 0 || close_attempted_ || close_admitted_) return false;
    close_admitted_ = true;
    return true;
  }
  bool observe_close(CloseObservation observation) {
    if (state_ != Life::stopping || !close_admitted_ || close_attempted_) return false;
    close_admitted_ = false;
    close_attempted_ = true;
    if (observation != CloseObservation::acknowledged) return false;
    state_ = Life::quiescent;
    return true;
  }
  bool release() {
    if (state_ != Life::quiescent) return false;
    state_ = Life::released;
    return true;
  }
  bool may_start_next() const { return state_ == Life::released; }

private:
  Life state_ = Life::active;
  bool close_admitted_ = false;
  bool close_attempted_ = false;
};

} // namespace wfrac_test
#endif
