#include "wfrac_transport/deadline_budget.hpp"

#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using wfrac_transport::DeadlineBudget;
using State = DeadlineBudget::State;
constexpr auto max_time = std::numeric_limits<std::int64_t>::max();

void require(bool condition) {
  if (!condition) throw std::runtime_error("deadline assertion failed");
}

struct Test {
  const char* name;
  void (*check)();
};

const std::array<Test, 8> tests{{
    {"one budget across operations and readiness hints", [] {
       DeadlineBudget budget(100, 10);
       require(budget.wait_timeout(100) == 10);
       require(budget.remaining(104) == 6);
       require(budget.wait_timeout(104) == 6);
       require(budget.remaining(108) == 2);
       require(budget.wait_timeout(109) == 1);
       require(budget.remaining(110) == 0 && budget.state() == State::expired);
       require(!budget.wait_timeout(110));
     }},
    {"overshoot and sticky expiry", [] {
       DeadlineBudget budget(20, 4);
       require(budget.wait_timeout(20) == 4);
       require(budget.remaining(25) == 0 && budget.state() == State::expired);
       require(!budget.wait_timeout(21) && budget.state() == State::expired);
     }},
    {"clock regression and sticky fault", [] {
       DeadlineBudget budget(10, 9);
       require(budget.remaining(15) == 4);
       require(!budget.wait_timeout(14) && budget.state() == State::clock_fault);
       require(!budget.wait_timeout(16) && budget.state() == State::clock_fault);
     }},
    {"negative clock sample", [] {
       DeadlineBudget budget(0, 8);
       require(!budget.wait_timeout(-1) && budget.state() == State::clock_fault);
       require(budget.remaining(0) == 0);
     }},
    {"invalid start, zero and negative durations", [] {
       for (auto budget : {DeadlineBudget(-1, 1), DeadlineBudget(0, 0),
                           DeadlineBudget(0, std::numeric_limits<std::int64_t>::min())}) {
         require(budget.state() == State::invalid_start && !budget.wait_timeout(0));
       }
     }},
    {"addition overflow", [] {
       DeadlineBudget budget(max_time - 1, 2);
       require(budget.state() == State::invalid_start && !budget.wait_timeout(max_time - 1));
     }},
    {"last representable deadline", [] {
       DeadlineBudget budget(max_time - 1, 1);
       require(budget.wait_timeout(max_time - 1) == 1);
       require(!budget.wait_timeout(max_time) && budget.state() == State::expired);
     }},
    {"signed wait cap preserves the absolute deadline", [] {
       constexpr auto max_wait = std::numeric_limits<int>::max();
       DeadlineBudget budget(0, max_time);
       require(budget.wait_timeout(0) == max_wait);
       require(budget.remaining(0) == max_time);
       require(budget.wait_timeout(max_time - max_wait) == max_wait);
       require(budget.wait_timeout(max_time - 1) == 1);
       require(!budget.wait_timeout(max_time));
     }},
}};
} // namespace

int main() {
  for (const auto& test : tests) {
    try {
      test.check();
      std::cout << "PASS " << test.name << '\n';
    } catch (const std::exception& error) {
      std::cerr << "FAIL " << test.name << ": " << error.what() << '\n';
      return 1;
    }
  }
  std::cout << "Deadline budget: " << tests.size() << '/' << tests.size() << " PASS\n";
}
