#ifndef WFRAC_TRANSPORT_DEADLINE_BUDGET_HPP
#define WFRAC_TRANSPORT_DEADLINE_BUDGET_HPP

#include <cstdint>
#include <optional>

namespace wfrac_transport {

// All samples and durations use the same integral time unit. Callers sample
// before a controllable wait and again after it returns. This does not preempt it.
class DeadlineBudget {
public:
  enum class State { active, invalid_start, clock_fault, expired };

  DeadlineBudget(std::int64_t start, std::int64_t duration);

  State state() const;

  std::int64_t remaining(std::int64_t now);

  // Never hand a wait API zero or a negative sentinel for an infinite wait.
  // A capped wait must still be followed by a new sample of this same budget.
  std::optional<int> wait_timeout(std::int64_t now);

private:
  std::int64_t last_;
  std::int64_t end_ = 0;
  State state_ = State::active;
};

} // namespace wfrac_transport

#endif
