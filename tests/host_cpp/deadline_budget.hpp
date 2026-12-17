#ifndef WFRAC_TEST_DEADLINE_BUDGET_HPP
#define WFRAC_TEST_DEADLINE_BUDGET_HPP

#include <cstdint>
#include <limits>
#include <optional>

namespace wfrac_test {

// All samples and durations use the same integral time unit. Callers sample
// before a controllable wait and again after it returns. This does not preempt it.
class DeadlineBudget {
public:
  enum class State { active, invalid_start, clock_fault, expired };

  DeadlineBudget(std::int64_t start, std::int64_t duration) : last_(start) {
    if (start < 0 || duration <= 0 ||
        start > std::numeric_limits<std::int64_t>::max() - duration) {
      state_ = State::invalid_start;
    } else {
      end_ = start + duration;
    }
  }

  State state() const { return state_; }

  std::int64_t remaining(std::int64_t now) {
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

  // Never hand a wait API zero or a negative sentinel for an infinite wait.
  // A capped wait must still be followed by a new sample of this same budget.
  std::optional<int> wait_timeout(std::int64_t now) {
    const auto left = remaining(now);
    if (left == 0) return std::nullopt;
    constexpr auto max_wait = std::numeric_limits<int>::max();
    return left > max_wait ? max_wait : static_cast<int>(left);
  }

private:
  std::int64_t last_;
  std::int64_t end_ = 0;
  State state_ = State::active;
};

} // namespace wfrac_test

#endif
