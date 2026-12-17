#ifndef WFRAC_TEST_OWNER_LIFECYCLE_HPP
#define WFRAC_TEST_OWNER_LIFECYCLE_HPP

namespace wfrac_test {

enum class Life { active, terminal_decided, stopping, quiescent, released };
enum class CloseObservation { acknowledged, failed, unknown };

// Test-only state model. Observations are supplied by the fixture.
class OwnerLifecycle {
public:
  Life state = Life::active;

  bool terminal() {
    if (state != Life::active) return false;
    state = Life::terminal_decided;
    return true;
  }
  bool callback_allowed() const { return state == Life::active; }
  bool begin_stop(unsigned in_flight) {
    if (state != Life::terminal_decided && state != Life::stopping) return false;
    state = Life::stopping;
    return in_flight == 0 && !close_attempted_;
  }
  bool observe_close(CloseObservation observation) {
    if (state != Life::stopping || close_attempted_) return false;
    close_attempted_ = true;
    if (observation != CloseObservation::acknowledged) return false;
    state = Life::quiescent;
    return true;
  }
  bool release() {
    if (state != Life::quiescent) return false;
    state = Life::released;
    return true;
  }
  bool may_start_next() const { return state == Life::released; }

private:
  bool close_attempted_ = false;
};

} // namespace wfrac_test
#endif
