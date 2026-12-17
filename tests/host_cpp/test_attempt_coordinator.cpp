#include "wfrac_transport/attempt_coordinator.hpp"
#include "wfrac_transport/scheme_policy.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>
#include <type_traits>

namespace {
using namespace wfrac_transport;
using Error = TransportError;
static_assert(!std::is_copy_constructible_v<AttemptCoordinator>);
static_assert(!std::is_copy_assignable_v<AttemptCoordinator>);
static_assert(!std::is_move_constructible_v<AttemptCoordinator>);
static_assert(!std::is_move_assignable_v<AttemptCoordinator>);
void check(bool value) { if (!value) throw std::runtime_error("coordinator assertion"); }
struct Fixture {
  DeadlineBudget budget{0, 10};
  OwnerLifecycle owner;
  TerminalResult result;
  AttemptCoordinator attempt{budget, owner, result};
  void finish(CloseObservation close) {
    check(attempt.begin_cleanup(0));
    const bool acknowledged = attempt.observe_close(close);
    if (acknowledged) check(attempt.release());
    attempt.finalize(acknowledged ? Cleanup::acknowledged :
                     close == CloseObservation::failed ? Cleanup::failed : Cleanup::unknown);
  }
};
using Test = std::pair<const char*, void(*)()>;
const Test tests[] = {
  {"A1 completion and publication order", [] {
    Fixture f; check(f.attempt.checkpoint(1) && f.attempt.decide(Error::none, {200,3}, true));
    check(f.result.publication().http_status == 0 && !f.result.scheme_evidence());
    f.finish(CloseObservation::acknowledged);
    check(f.result.publication().body_size == 3 && f.attempt.may_start_next());
  }},
  {"A2 expiry rejects new I/O", [] {
    Fixture f; check(!f.attempt.checkpoint(10) && !f.attempt.checkpoint(11));
    check(f.result.error() == Error::timeout && f.owner.state() == Life::terminal_decided);
  }},
  {"A3 clock fault", [] {
    Fixture f; check(f.attempt.checkpoint(5) && !f.attempt.checkpoint(4));
    check(f.result.error() == Error::io_failure && !f.attempt.checkpoint(6));
  }},
  {"A4 terminal decision sticky", [] {
    Fixture f; check(f.attempt.decide(Error::timeout, {}, false));
    check(!f.attempt.decide(Error::none, {200,3}, true));
    f.finish(CloseObservation::acknowledged);
    check(f.result.error() == Error::timeout && f.result.publication().http_status == 0);
  }},
  {"A5 no success before cleanup", [] {
    Fixture f; check(f.attempt.decide(Error::none, {429,3}, true));
    check(f.result.publication().http_status == 0 && !f.result.scheme_evidence());
    f.finish(CloseObservation::failed);
    check(f.result.error() == Error::io_failure && f.result.publication().http_status == 0);
    for (const auto error : {Error::none, Error::response_too_large}) {
      for (const bool closed : {false, true}) {
        Fixture early;
        check(early.attempt.decide(error, {429,3}, true));
        if (closed) {
          check(early.attempt.begin_cleanup(0));
          check(early.attempt.observe_close(CloseObservation::acknowledged));
        } else {
          check(!early.attempt.begin_cleanup(1));
        }
        early.attempt.finalize(Cleanup::acknowledged);
        const auto response = early.result.publication();
        check(early.result.finalized() && !early.attempt.may_start_next() &&
              early.result.error() == (error == Error::none ? Error::io_failure : error) &&
              response.http_status == 0 && response.body_size == 0 &&
              !early.result.scheme_evidence());
      }
    }
  }},
  {"A6 inflight blocks release", [] {
    Fixture f; check(f.attempt.decide(Error::none, {200,3}, true));
    check(!f.attempt.begin_cleanup(1) && !f.attempt.release() && !f.attempt.may_start_next());
    check(!f.attempt.observe_close(CloseObservation::acknowledged));
  }},
  {"A7 drained later without republishing", [] {
    Fixture f; check(f.attempt.decide(Error::none, {200,3}, true));
    check(!f.attempt.begin_cleanup(1));
    f.attempt.finalize(Cleanup::unknown);
    check(f.result.error() == Error::io_failure && !f.result.scheme_evidence());
    f.finish(CloseObservation::acknowledged);
    check(f.attempt.may_start_next() && f.result.error() == Error::io_failure &&
          f.result.publication().http_status == 0 && !f.result.scheme_evidence());
    check(!f.attempt.decide(Error::none, {200,3}, true));
  }},
  {"A8 failed and unknown close sticky", [] {
    for (auto close : {CloseObservation::failed, CloseObservation::unknown}) {
      Fixture f; check(f.attempt.decide(Error::none, {200,3}, true)); f.finish(close);
      check(!f.attempt.begin_cleanup(0) && !f.attempt.observe_close(CloseObservation::acknowledged));
      f.attempt.finalize(Cleanup::acknowledged);
      check(!f.attempt.release() && !f.attempt.may_start_next() &&
            f.result.error() == Error::io_failure && !f.result.scheme_evidence());
    }
  }},
  {"A9 overflow and SchemeCache", [] {
    Fixture f; check(f.attempt.decide(Error::response_too_large, {200,5}, true));
    f.finish(CloseObservation::failed);
    SchemeCache cache{SchemeKnowledge::http_confirmed};
    const auto evidence = f.result.scheme_evidence();
    if (evidence) observe_scheme_attempt(&cache, TransportScheme::https, *evidence);
    check(!evidence && cache.knowledge == SchemeKnowledge::http_confirmed &&
          f.result.error() == Error::response_too_large && f.result.publication().http_status == 0);
  }},
  {"A10 completion deadline separate from cleanup", [] {
    Fixture f; check(f.attempt.checkpoint(9) && f.attempt.decide(Error::none, {429,2}, true));
    check(f.budget.remaining(25) == 0);
    f.finish(CloseObservation::acknowledged);
    check(f.result.error() == Error::none && f.result.publication().http_status == 429);
  }},
};
}
int main() {
  unsigned passed = 0;
  for (const auto& test : tests) {
    try { test.second(); ++passed; std::cout << "PASS " << test.first << '\n'; }
    catch (const std::exception& e) { std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; return 1; }
  }
  std::cout << "Attempt coordinator: " << passed << '/' << sizeof(tests) / sizeof(tests[0]) << " PASS\n";
}
