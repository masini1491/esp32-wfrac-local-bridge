#ifndef WFRAC_TRANSPORT_ATTEMPT_COORDINATOR_HPP
#define WFRAC_TRANSPORT_ATTEMPT_COORDINATOR_HPP

#include "wfrac_transport/deadline_budget.hpp"
#include "wfrac_transport/owner_lifecycle.hpp"
#include "wfrac_transport/terminal_result.hpp"

namespace wfrac_transport {

// Borrowed models must outlive the coordinator and remain at stable addresses.
// For a coordinated attempt, route transitions through this coordinator. Do not
// independently reset or mutate its models. Callers serialize operations and
// supply clock and cleanup observations. This class owns no SDK resources.
class AttemptCoordinator {
public:
  using Error = TerminalResult::Error;
  using Response = TerminalResult::Response;

  AttemptCoordinator(DeadlineBudget& budget, OwnerLifecycle& owner, TerminalResult& result);
  AttemptCoordinator(const AttemptCoordinator&) = delete;
  AttemptCoordinator& operator=(const AttemptCoordinator&) = delete;
  AttemptCoordinator(AttemptCoordinator&&) = delete;
  AttemptCoordinator& operator=(AttemptCoordinator&&) = delete;

  bool decide(Error error, Response response, bool established);
  bool checkpoint(std::int64_t now);
  bool begin_cleanup(unsigned in_flight);
  bool observe_close(CloseObservation observation);
  bool release();
  void finalize(Cleanup cleanup);
  bool may_start_next() const;

private:
  DeadlineBudget& budget_;
  OwnerLifecycle& owner_;
  TerminalResult& result_;
};

} // namespace wfrac_transport
#endif
