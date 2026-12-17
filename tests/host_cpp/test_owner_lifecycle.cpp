#include "wfrac_transport/owner_lifecycle.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
using namespace wfrac_transport;
void check(bool ok) { if (!ok) throw std::runtime_error("lifecycle assertion"); }
using Test = std::pair<const char*, void(*)()>;
const Test tests[] = {
  {"O1 ordered lifecycle", [] {
    OwnerLifecycle o; check(o.state() == Life::active && o.terminal());
    check(o.state() == Life::terminal_decided && o.begin_stop(0));
    check(o.state() == Life::stopping && o.observe_close(CloseObservation::acknowledged));
    check(o.state() == Life::quiescent && o.release() && o.state() == Life::released);
  }},
  {"O2 duplicate terminal", [] {
    OwnerLifecycle o; check(o.terminal() && !o.terminal() && o.state() == Life::terminal_decided);
  }},
  {"O3 callbacks after terminal", [] {
    OwnerLifecycle o; check(o.callback_allowed() && o.terminal() && !o.callback_allowed());
    check(o.begin_stop(0) && !o.callback_allowed());
  }},
  {"O4 inflight blocks close and release", [] {
    OwnerLifecycle o; check(o.terminal() && !o.begin_stop(1));
    check(o.state() == Life::stopping && !o.observe_close(CloseObservation::acknowledged));
    check(!o.release() && !o.may_start_next());
  }},
  {"O5 drained callback permits close", [] {
    OwnerLifecycle o; check(o.terminal() && !o.begin_stop(1));
    check(!o.observe_close(CloseObservation::acknowledged) && !o.release() && !o.may_start_next());
    check(o.begin_stop(0) && o.observe_close(CloseObservation::acknowledged) && o.release());
  }},
  {"O6 failed close quarantines", [] {
    OwnerLifecycle o; check(o.terminal() && o.begin_stop(0));
    check(!o.observe_close(CloseObservation::failed) && !o.release() && !o.may_start_next());
  }},
  {"O7 unknown is not acknowledgement", [] {
    OwnerLifecycle o; check(o.terminal() && o.begin_stop(0));
    check(!o.observe_close(CloseObservation::unknown) && !o.release() && !o.may_start_next());
  }},
  {"O8 failed or unknown cannot close twice", [] {
    for (auto close : {CloseObservation::failed, CloseObservation::unknown}) {
      OwnerLifecycle o; check(o.terminal() && o.begin_stop(0) && !o.observe_close(close));
      check(!o.begin_stop(0) && !o.observe_close(CloseObservation::acknowledged));
      check(!o.release() && !o.may_start_next());
    }
  }},
  {"O9 early and double release", [] {
    OwnerLifecycle o; check(!o.observe_close(CloseObservation::acknowledged));
    check(!o.release() && o.terminal() && !o.release());
    check(!o.observe_close(CloseObservation::acknowledged) && o.begin_stop(0));
    check(!o.begin_stop(0) && !o.release());
    check(o.observe_close(CloseObservation::acknowledged) && !o.observe_close(CloseObservation::acknowledged));
    check(o.release() && !o.release() && !o.observe_close(CloseObservation::acknowledged));
  }},
  {"O10 next attempt only after release", [] {
    OwnerLifecycle o; check(!o.may_start_next() && o.terminal() && !o.may_start_next());
    check(o.begin_stop(0) && o.observe_close(CloseObservation::acknowledged) && !o.may_start_next());
    check(o.release() && o.may_start_next());
  }},
};
}
int main() {
  unsigned passed = 0;
  for (const auto& test : tests) {
    try { test.second(); ++passed; std::cout << "PASS " << test.first << '\n'; }
    catch (const std::exception& e) { std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; return 1; }
  }
  std::cout << "Owner lifecycle: " << passed << '/' << sizeof(tests) / sizeof(tests[0]) << " PASS\n";
}
