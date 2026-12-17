#include "wfrac_transport/terminal_result.hpp"

#include <iostream>
#include <stdexcept>
#include <utility>

#include "wfrac_transport/deadline_budget.hpp"
#include "wfrac_transport/scheme_policy.hpp"

namespace {
using wfrac_transport::Cleanup;
using wfrac_transport::DeadlineBudget;
using wfrac_transport::TerminalResult;
using Error = TerminalResult::Error;
using namespace wfrac_transport;

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

bool empty(const TerminalResult& result) {
  return result.publication().http_status == 0 && result.publication().body_size == 0;
}

void overflow(bool established, Cleanup cleanup) {
  TerminalResult result;
  require(result.decide(Error::response_too_large, {429, 7}, established), "decision recorded");
  require(empty(result) && !result.scheme_evidence(), "no publication before cleanup");
  result.finalize(cleanup);
  const bool eligible = established && cleanup == Cleanup::acknowledged;
  require(result.error() == Error::response_too_large, "overflow diagnostic preserved");
  require(result.publication().http_status == (eligible ? 429 : 0) &&
          result.publication().body_size == 0, "overflow status-only publication");
  const auto evidence = result.scheme_evidence();
  require(evidence.has_value() == eligible, "scheme evidence eligibility");
  SchemeCache cache{SchemeKnowledge::http_confirmed};
  if (evidence) {
    require(*evidence == Error::response_too_large, "eligible overflow evidence type");
    const auto decision = observe_scheme_attempt(&cache, TransportScheme::https, *evidence);
    require(decision.scheme_confirmed && decision.next_action == SchemeNextAction::stop,
            "eligible overflow feeds real scheme policy");
  }
  require(cache.knowledge == (eligible ? SchemeKnowledge::https_confirmed :
                                         SchemeKnowledge::http_confirmed), "scheme cache content");
}

using Test = std::pair<const char*, void(*)()>;
const Test tests[] = {
    {"overflow established / acknowledged", [] { overflow(true, Cleanup::acknowledged); }},
    {"overflow established / failed", [] { overflow(true, Cleanup::failed); }},
    {"overflow established / unknown", [] { overflow(true, Cleanup::unknown); }},
    {"overflow unestablished / acknowledged", [] { overflow(false, Cleanup::acknowledged); }},
    {"overflow unestablished / failed", [] { overflow(false, Cleanup::failed); }},
    {"overflow unestablished / unknown", [] { overflow(false, Cleanup::unknown); }},
    {"completion before deadline, safe cleanup later", [] {
       DeadlineBudget budget(0, 10);
       TerminalResult result;
       require(budget.remaining(8) == 2, "response completed in budget");
       result.decide(Error::none, {429, 3}, true);
       require(empty(result) && !result.scheme_evidence(), "pending cleanup gate");
       require(budget.remaining(20) == 0, "cleanup after deadline");
       result.finalize(Cleanup::acknowledged);
       require(result.error() == Error::none && result.publication().http_status == 429 &&
               result.publication().body_size == 3 && result.scheme_evidence() == Error::none,
               "completed non-2xx publication");
     }},
    {"late completion and primary error survive cleanup", [] {
       DeadlineBudget budget(0, 10);
       TerminalResult result;
       require(budget.remaining(10) == 0, "completion at deadline");
       result.decide(Error::timeout, {200, 3}, true);
       require(!result.decide(Error::none, {200, 3}, true), "late event ignored");
       result.finalize(Cleanup::failed);
       require(result.error() == Error::timeout && empty(result) && !result.scheme_evidence(),
               "primary timeout preserved");
     }},
    {"invalid or incomplete framing publishes nothing", [] {
       TerminalResult result;
       result.decide(Error::io_failure, {200, 2}, true);
       result.finalize(Cleanup::acknowledged);
       require(result.error() == Error::io_failure && empty(result) && !result.scheme_evidence(),
               "framing error preserved");
     }},
    {"success cannot survive failed or unknown cleanup", [] {
       for (const auto cleanup : {Cleanup::failed, Cleanup::unknown}) {
         TerminalResult result;
         result.decide(Error::none, {200, 3}, true);
         result.finalize(cleanup);
         result.finalize(Cleanup::acknowledged);
         require(!result.decide(Error::none, {200, 3}, true) &&
                 result.error() == Error::io_failure && empty(result) && !result.scheme_evidence(),
                 "failed publication cannot be retried");
       }
     }},
    {"overflow without a status stays diagnostic only", [] {
       TerminalResult result;
       result.decide(Error::response_too_large, {0, 2}, true);
       result.finalize(Cleanup::acknowledged);
       require(result.error() == Error::response_too_large && empty(result) &&
               !result.scheme_evidence(), "missing overflow status");
     }},
};
} // namespace

int main() {
  unsigned passed = 0;
  for (const auto& test : tests) {
    try {
      test.second();
      ++passed;
      std::cout << "PASS " << test.first << '\n';
    } catch (const std::exception& error) {
      std::cerr << "FAIL " << test.first << ": " << error.what() << '\n';
      return 1;
    }
  }
  std::cout << "Terminal result: " << passed << '/' << sizeof(tests) / sizeof(tests[0]) << " PASS\n";
}
