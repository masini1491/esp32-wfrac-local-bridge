#include "backend_cleanup_evidence.hpp"
#include "wfrac_transport/attempt_coordinator.hpp"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
using namespace wfrac_transport;
using namespace wfrac_transport::espidf;

void check(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

struct Attempt {
  DeadlineBudget budget{0, 10};
  OwnerLifecycle owner;
  TerminalResult result;
  AttemptCoordinator coordinator{budget, owner, result};

  void decide(TransportError error = TransportError::none) {
    check(coordinator.checkpoint(1) && coordinator.decide(error, {200, 3}, true),
          "response decided before deadline");
  }

  void expect_no_publication(TransportError error) const {
    const auto response = result.publication();
    check(result.finalized() && result.error() == error && response.http_status == 0 &&
          response.body_size == 0 && !result.scheme_evidence(), "terminal result stays private");
  }
};

using Test = std::pair<const char*, void(*)()>;
const Test tests[] = {
  {"A01 missing close has no observation", [] {
    BackendCleanupEvidence evidence;
    check(!evidence.observation(), "missing close must not yield an observation to submit");
  }},
  {"A02 bare close success is unknown", [] {
    BackendCleanupEvidence evidence;
    check(evidence.record_close(BackendCloseResult::succeeded) &&
          evidence.observation() == CloseObservation::unknown, "independent retirement required");
  }},
  {"A03 first failure is failed", [] {
    BackendCleanupEvidence evidence;
    check(evidence.record_close(BackendCloseResult::failed) &&
          evidence.observation() == CloseObservation::failed, "first failure retained");
  }},
  {"A04 cleanup success cannot mask close failure", [] {
    BackendCleanupEvidence evidence;
    evidence.record_close(BackendCloseResult::failed);
    evidence.cleanup_succeeded = true;
    evidence.retirement_observed = true;
    check(evidence.observation() == CloseObservation::failed, "aggregate success cannot mask failure");
  }},
  {"A05 later success cannot replace first failure", [] {
    BackendCleanupEvidence evidence;
    evidence.record_close(BackendCloseResult::failed);
    check(!evidence.record_close(BackendCloseResult::succeeded) &&
          evidence.observation() == CloseObservation::failed, "first close is sticky");
  }},
  {"A06 cleanup alone cannot acknowledge", [] {
    BackendCleanupEvidence evidence;
    evidence.cleanup_succeeded = true;
    check(!evidence.observation(), "cleanup is not a close observation");
    evidence.record_close(BackendCloseResult::succeeded);
    check(evidence.observation() == CloseObservation::unknown, "cleanup is not retirement evidence");
  }},
  {"A07 pending or in-flight does not consume close admission", [] {
    for (const bool pending : {false, true}) {
      Attempt attempt;
      attempt.decide();
      BackendCleanupEvidence evidence;
      evidence.callback_pending = pending;
      evidence.callback_in_flight = !pending;
      check(!attempt.coordinator.begin_cleanup(1) && !evidence.observation() &&
            !attempt.coordinator.release() && !attempt.coordinator.may_start_next(),
            "callback blocks close without an attempted observation");
      attempt.coordinator.finalize(Cleanup::unknown);
      attempt.expect_no_publication(TransportError::io_failure);
      evidence.callback_pending = evidence.callback_in_flight = false;
      check(attempt.coordinator.begin_cleanup(0), "drain permits the first close");
      check(evidence.record_close(BackendCloseResult::succeeded), "first close recorded after drain");
      evidence.retirement_observed = true;
      check(evidence.observation() == CloseObservation::acknowledged &&
            attempt.coordinator.observe_close(*evidence.observation()) &&
            attempt.coordinator.release() && attempt.coordinator.may_start_next(),
            "real coordinator can release after drain");
      attempt.coordinator.finalize(Cleanup::acknowledged);
      attempt.expect_no_publication(TransportError::io_failure);

      // A recorded success is insufficient while either callback guard is set.
      evidence.callback_pending = pending;
      evidence.callback_in_flight = !pending;
      check(evidence.observation() == CloseObservation::unknown, "callback vetoes acknowledgement");
    }
  }},
  {"A08 destroy or contradictory evidence cannot acknowledge", [] {
    BackendCleanupEvidence evidence;
    evidence.destroy_succeeded = true;
    check(!evidence.observation(), "destroy is not a close observation");
    evidence.record_close(BackendCloseResult::succeeded);
    check(evidence.observation() == CloseObservation::unknown, "destroy is not retirement evidence");
    evidence.retirement_observed = evidence.retirement_contradicted = true;
    check(evidence.observation() == CloseObservation::unknown, "contradiction vetoes acknowledgement");
  }},
  {"A09 complete observations pass the coordinator release gate", [] {
    Attempt attempt;
    attempt.decide();
    check(attempt.coordinator.begin_cleanup(0), "close admission");
    BackendCleanupEvidence evidence;
    evidence.record_close(BackendCloseResult::succeeded);
    evidence.retirement_observed = true;
    check(evidence.observation() == CloseObservation::acknowledged &&
          attempt.coordinator.observe_close(*evidence.observation()), "acknowledged close");
    check(attempt.result.publication().http_status == 0 && !attempt.result.scheme_evidence() &&
          !attempt.coordinator.may_start_next(), "close alone does not publish or allow reuse");
    check(attempt.coordinator.release() && attempt.coordinator.may_start_next(), "owner released");
    attempt.coordinator.finalize(Cleanup::acknowledged);
    const auto response = attempt.result.publication();
    check(attempt.result.finalized() && attempt.result.error() == TransportError::none &&
          response.http_status == 200 && response.body_size == 3 &&
          attempt.result.scheme_evidence() == TransportError::none, "published after release");
  }},
  {"A10 attempted failed or unknown close consumes admission", [] {
    for (const auto outcome : {BackendCloseResult::failed, BackendCloseResult::unknown}) {
      for (const auto error : {TransportError::none, TransportError::response_too_large}) {
        Attempt attempt;
        attempt.decide(error);
        BackendCleanupEvidence evidence;
        check(!evidence.observation() && attempt.coordinator.begin_cleanup(0),
              "an unattempted close does not submit an observation");
        check(evidence.record_close(outcome), "close was attempted");
        const auto expected = outcome == BackendCloseResult::failed
            ? CloseObservation::failed : CloseObservation::unknown;
        check(evidence.observation() == expected &&
              !attempt.coordinator.observe_close(*evidence.observation()),
              "attempted failure or unknown consumes admission without acknowledgement");
        attempt.coordinator.finalize(Cleanup::acknowledged);
        const auto final_error = error == TransportError::none ? TransportError::io_failure : error;
        attempt.expect_no_publication(final_error);

        evidence.cleanup_succeeded = evidence.destroy_succeeded = evidence.retirement_observed = true;
        check(!evidence.record_close(BackendCloseResult::succeeded) &&
              evidence.observation() == expected, "late success cannot replace first close evidence");
        check(!attempt.coordinator.begin_cleanup(0) &&
              !attempt.coordinator.observe_close(CloseObservation::acknowledged) &&
              !attempt.coordinator.release() && !attempt.coordinator.may_start_next(),
              "late success cannot close again or release");
        check(!attempt.coordinator.decide(TransportError::none, {200, 3}, true),
              "late success cannot decide a replacement result");
        attempt.coordinator.finalize(Cleanup::acknowledged);
        attempt.expect_no_publication(final_error);
      }
    }
  }},
};
}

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
  std::cout << "Backend cleanup evidence: " << passed << '/' << sizeof(tests) / sizeof(tests[0])
            << " PASS\n";
}
