#ifndef WFRAC_TRANSPORT_OWNER_LIFECYCLE_HPP
#define WFRAC_TRANSPORT_OWNER_LIFECYCLE_HPP

namespace wfrac_transport {

enum class Life { active, terminal_decided, stopping, quiescent, released };
enum class CloseObservation { acknowledged, failed, unknown };

// State advances from caller-supplied observations. This does not observe resources.
class OwnerLifecycle {
public:
  Life state() const;

  bool terminal();
  bool callback_allowed() const;
  bool begin_stop(unsigned in_flight);
  bool observe_close(CloseObservation observation);
  bool release();
  bool may_start_next() const;

private:
  Life state_ = Life::active;
  bool close_admitted_ = false;
  bool close_attempted_ = false;
};

} // namespace wfrac_transport
#endif
