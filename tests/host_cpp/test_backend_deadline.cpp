#include "private_attempt_storage.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace wfrac_transport;
using namespace wfrac_transport::espidf;
using Slot = PrivateAttemptStorage<4, 2>;
void check(bool value) { if (!value) throw std::runtime_error("backend deadline assertion"); }
struct Fixture {
  Slot slot;
  Slot::Token token;
  std::array<std::uint8_t, 4> caller{9,9,9,9};
  TransportResponse response{999,999};
  unsigned calls = 0;
  explicit Fixture(std::int64_t start = 0, std::int64_t duration = 10)
      : token(slot.start(4, start, duration).value()) {}
  std::optional<int> begin(std::int64_t now) {
    auto timeout = slot.begin_operation(token, now);
    if (timeout) ++calls;
    return timeout;
  }
  void untouched() {
    check((caller == std::array<std::uint8_t,4>{9,9,9,9}) &&
          response.http_status == 999 && response.body_size == 999);
  }
  void refused(TransportError error, unsigned expected_calls) {
    check(calls == expected_calls && slot.result(token)->decided() &&
          slot.result(token)->error() == error && !slot.publish(token,{caller.data(),4},response));
    untouched();
  }
  void release() {
    auto evidence = slot.cleanup_evidence(token).value();
    check(slot.begin_cleanup(token,evidence) && evidence.record_close(BackendCloseResult::succeeded));
    evidence.observe_retirement();
    check(slot.observe_close(token,evidence) && slot.release(token));
    check(slot.finalize(token,Cleanup::acknowledged));
  }
};
using Test = std::pair<const char*, void(*)()>;
struct Script {
  std::vector<int>& events;
  const std::int64_t* samples;
  unsigned next = 0;
  std::int64_t operator()() noexcept { events.push_back(1); return samples[next++]; }
};
struct Backend {
  std::vector<int>& events;
  unsigned calls = 0;
  int timeout = 0;
  int operator()(int value) noexcept { events.push_back(2); ++calls; timeout=value; return 42; }
};
const Test tests[] = {
  {"D01 synchronous ordering", [] {
    Fixture f; std::vector<int> events; const std::int64_t samples[]={1,2};
    Script clock{events,samples}; Backend backend{events};
    auto value=f.slot.synchronous_operation(f.token,clock,backend);
    check(value && *value==42 && backend.calls==1 && backend.timeout==9 && clock.next==2);
    check((events==std::vector<int>{1,2,1})); f.untouched();
    check(f.slot.complete(f.token,2,TransportError::none,200,true));
  }},
  {"D02 late result rejected", [] {
    Fixture f; std::vector<int> events; const std::int64_t samples[]={1,10};
    Script clock{events,samples}; Backend backend{events};
    check(!f.slot.synchronous_operation(f.token,clock,backend));
    check(backend.calls==1 && clock.next==2 && (events==std::vector<int>{1,2,1}));
    f.refused(TransportError::timeout,0);
    f.release();
    check(f.slot.result(f.token)->finalized() &&
          f.slot.result(f.token)->error()==TransportError::timeout &&
          !f.slot.publish(f.token,{f.caller.data(),4},f.response));
    f.untouched();
  }},
  {"D03 regressed post sample", [] {
    Fixture f; std::vector<int> events; const std::int64_t samples[]={3,2};
    Script clock{events,samples}; Backend backend{events};
    check(!f.slot.synchronous_operation(f.token,clock,backend));
    check(backend.calls==1 && clock.next==2); f.refused(TransportError::io_failure,0);
  }},
  {"D04 denied dispatch", [] {
    Fixture f; std::vector<int> events; const std::int64_t samples[]={10};
    Script clock{events,samples}; Backend backend{events};
    check(!f.slot.synchronous_operation(f.token,clock,backend));
    check(backend.calls==0 && clock.next==1 && (events==std::vector<int>{1}));
    f.refused(TransportError::timeout,0);
  }},
  {"D05 sequential shared budget", [] {
    Fixture f; std::vector<int> events; const std::int64_t samples[]={1,3,4,6};
    Script clock{events,samples}; Backend backend{events};
    check(f.slot.synchronous_operation(f.token,clock,backend)==42 && backend.timeout==9);
    check(f.slot.synchronous_operation(f.token,clock,backend)==42 && backend.timeout==6);
    check(backend.calls==2 && clock.next==4 && (events==std::vector<int>{1,2,1,1,2,1}));
    f.untouched();
  }},
  {"C01 positive timeout", [] {
    Fixture f; check(f.begin(0) == 10 && f.calls == 1 && f.slot.end_operation(f.token, 1));
    f.untouched();
  }},
  {"C02 shared shrinking budget", [] {
    Fixture f; check(f.begin(0) == 10 && f.slot.end_operation(f.token,3));
    check(f.begin(3) == 7 && f.slot.end_operation(f.token,7));
    check(f.begin(7) == 3 && f.slot.end_operation(f.token,8) && f.calls == 3);
  }},
  {"C03 unavailable pending operation", [] {
    Fixture f; check(f.begin(0) == 10 && !f.begin(1) && f.calls == 1);
    check(!f.slot.complete(f.token,1,TransportError::none,200,true));
    f.untouched(); check(f.slot.end_operation(f.token,2));
  }},
  {"C04 exact deadline", [] {
    Fixture f; check(!f.begin(10)); f.refused(TransportError::timeout,0);
  }},
  {"C05 regression", [] {
    Fixture f; check(f.begin(3) == 7 && f.slot.end_operation(f.token,4));
    check(!f.begin(3)); f.refused(TransportError::io_failure,1);
  }},
  {"C06 invalid start", [] {
    Fixture f(-1, 10); check(!f.begin(0)); f.refused(TransportError::invalid_argument,0);
  }},
  {"C07 signed timeout clamp", [] {
    Fixture f(0, std::numeric_limits<std::int64_t>::max());
    check(f.begin(0) == std::numeric_limits<int>::max() && f.slot.end_operation(f.token,1));
    check(f.begin(std::numeric_limits<std::int64_t>::max()-1) == 1 && f.calls == 2);
  }},
  {"C08 fresh sample after early return", [] {
    Fixture f; check(f.begin(0) == 10 && f.slot.end_operation(f.token,6));
    check(f.begin(6) == 4 && f.calls == 2 && f.slot.end_operation(f.token,7));
  }},
  {"C09 late success refused", [] {
    Fixture f; check(f.begin(1) == 9 && !f.slot.end_operation(f.token,10));
    check(!f.slot.complete(f.token,10,TransportError::none,200,true));
    f.refused(TransportError::timeout,1); f.release();
    check(!f.slot.publish(f.token,{f.caller.data(),4},f.response)); f.untouched();
  }},
  {"C10 terminal prevents I/O", [] {
    Fixture f; check(f.slot.complete(f.token,1,TransportError::none,200,true));
    check(!f.begin(2) && f.calls == 0 && f.slot.result(f.token)->error() == TransportError::none);
    f.untouched();
  }},
  {"C11 stale generation cannot affect current budget", [] {
    Fixture f; const auto old=f.token;
    check(f.slot.complete(old,1,TransportError::none,200,true)); f.release();
    check(f.slot.abandon(old)); f.token=f.slot.start(4,100,10).value();
    check(!f.slot.begin_operation(old,1000) && !f.slot.end_operation(old,-1));
    check(!f.slot.result(f.token)->decided() && f.begin(100) == 10 && f.calls == 1);
    check(f.slot.end_operation(f.token,101)); f.untouched();
  }},
  {"C12 timeout is not cleanup evidence", [] {
    Fixture f; check(!f.begin(10)); f.refused(TransportError::timeout,0);
    auto evidence=f.slot.cleanup_evidence(f.token).value();
    check(!evidence.observation() && !f.slot.observe_close(f.token,evidence));
    check(!f.slot.release(f.token) && f.slot.finalize(f.token,Cleanup::acknowledged));
    check(f.slot.abandon(f.token) && !f.slot.start(4,0,10)); f.untouched();
  }},
};
}
int main() {
  unsigned passed=0;
  for (const auto& test : tests) {
    try { test.second(); ++passed; std::cout << "PASS " << test.first << '\n'; }
    catch (const std::exception& e) { std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; return 1; }
  }
  std::cout << "Backend deadline: " << passed << '/' << sizeof(tests)/sizeof(tests[0]) << " PASS\n";
}
