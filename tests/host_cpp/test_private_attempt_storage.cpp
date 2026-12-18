#include "private_attempt_storage.hpp"
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {
using namespace wfrac_transport;
using namespace wfrac_transport::espidf;
using Slot = PrivateAttemptStorage<4>;
using Bytes = std::array<std::uint8_t, 4>;
constexpr Bytes payload{1,2,3,4};
constexpr Bytes sentinel{9,9,9,9};
static_assert(!std::is_copy_constructible_v<Slot> && !std::is_copy_assignable_v<Slot>);
static_assert(!std::is_move_constructible_v<Slot> && !std::is_move_assignable_v<Slot>);

void check(bool ok) { if (!ok) throw std::runtime_error("private storage assertion"); }
struct Fixture {
  Slot slot;
  Slot::Token token;
  Bytes caller = sentinel;
  TransportResponse response{999,999};
  Slot::CleanupEvidence evidence;
  explicit Fixture(std::size_t cap = 4) : token(slot.start(cap, 0, 10).value()),
      evidence(slot.cleanup_evidence(token).value()) {}
  bool publish() { return slot.publish(token, {caller.data(),caller.size()}, response); }
  void complete(int status = 200) { check(slot.complete(token, 1, TransportError::none, status, true)); }
  void close(BackendCloseResult outcome = BackendCloseResult::succeeded) {
    check(slot.begin_cleanup(token, evidence));
    check(evidence.record_close(outcome));
    evidence.observe_retirement();
    const auto observation = evidence.observation();
    check(observation.has_value());
    const bool ack = slot.observe_close(token, evidence);
    check(ack == (outcome == BackendCloseResult::succeeded));
    if (ack) check(slot.release(token));
    check(slot.finalize(token, ack ? Cleanup::acknowledged : Cleanup::unknown));
  }
  void untouched() {
    check(caller == sentinel && response.http_status == 999 && response.body_size == 999);
  }
};
using Test = std::pair<const char*, void(*)()>;
const Test tests[] = {
  {"B01 caller pointer never retained", [] {
    Fixture f;
    { Bytes temporary = payload; check(f.slot.collect(f.token, {temporary.data(),4}));
      temporary.fill(0); }
    f.untouched(); f.complete(); f.close(); check(f.publish() && f.caller == payload);
  }},
  {"B02 segmented collection", [] {
    Fixture f; check(f.slot.collect(f.token,{payload.data(),1}));
    check(f.slot.collect(f.token,{payload.data()+1,3})); f.complete(); f.close();
    check(f.publish() && f.caller == payload && f.response.body_size == 4);
  }},
  {"B03 exact effective capacity", [] {
    for (std::size_t limit : {2U,4U,8U}) {
      Fixture f(limit); const auto count = std::min<std::size_t>(limit,4);
      check(f.slot.collect(f.token,{payload.data(),count})); f.complete(); f.close();
      check(f.publish() && f.response.body_size == count);
      for(std::size_t i=0;i<4;++i) check(f.caller[i] == (i<count ? payload[i] : sentinel[i]));
    }
  }},
  {"B04 overflow sticky and no partial publication", [] {
    Fixture f(2); check(f.slot.collect(f.token,{payload.data(),1}));
    check(!f.slot.collect(f.token,{payload.data(),2}) && !f.slot.collect(f.token,{payload.data(),1}));
    f.complete(); f.close(); check(f.publish() && f.caller == sentinel && f.response.body_size == 0);
    check(f.slot.result(f.token)->error() == TransportError::response_too_large);
  }},
  {"B05 null input fails closed", [] {
    Fixture f; check(f.slot.collect(f.token,{nullptr,0}));
    check(!f.slot.collect(f.token,{nullptr,1}) && !f.slot.collect(f.token,{payload.data(),1}));
    f.complete(); f.close(); check(!f.publish()); f.untouched();
    check(f.slot.result(f.token)->error() == TransportError::io_failure);
    Fixture g; check(g.slot.collect(g.token,{payload.data(),4})); g.complete(); g.close();
    check(!g.slot.publish(g.token,{nullptr,4},g.response)); g.untouched();
    check(!g.slot.publish(g.token,{g.caller.data(),3},g.response)); g.untouched();
  }},
  {"B06 no publication before decision", [] {
    Fixture f; check(f.slot.collect(f.token,{payload.data(),4}));
    check(!f.publish() && !f.slot.abandon(f.token)); f.untouched();
  }},
  {"B07 close and release required", [] {
    Fixture f; check(f.slot.collect(f.token,{payload.data(),4})); f.complete();
    check(!f.publish() && f.slot.begin_cleanup(f.token,f.evidence));
    check(f.evidence.record_close(BackendCloseResult::succeeded));
    f.evidence.observe_retirement();
    check(f.slot.observe_close(f.token,f.evidence) && !f.publish()); f.untouched();
    check(f.slot.release(f.token) && !f.publish()); f.untouched();
    check(f.slot.finalize(f.token,Cleanup::acknowledged) && f.publish());
  }},
  {"B08 non-2xx success publishes once", [] {
    Fixture f; check(f.slot.collect(f.token,{payload.data(),4})); f.complete(429); f.close();
    check(!f.slot.start(4,0,10) && f.publish() && f.response.http_status == 429 && f.caller == payload);
    f.caller = sentinel; f.response = {999,999}; check(!f.publish()); f.untouched();
    check(f.slot.start(4,0,10).has_value());
  }},
  {"B09 overflow metadata only", [] {
    Fixture f(1); check(!f.slot.collect(f.token,{payload.data(),4})); f.complete(429); f.close();
    check(f.publish() && f.caller == sentinel && f.response.http_status == 429 && f.response.body_size == 0);
    check(f.slot.result(f.token)->scheme_evidence() == TransportError::response_too_large);
  }},
  {"B10 failed and unknown close withhold publication", [] {
    for (auto outcome : {BackendCloseResult::failed,BackendCloseResult::unknown}) {
      for (bool overflow : {false,true}) {
        Fixture f(overflow ? 1 : 4);
        check(f.slot.collect(f.token,{payload.data(),4}) != overflow); f.complete(); f.close(outcome);
        check(!f.publish() && !f.slot.release(f.token) && !f.slot.result(f.token)->scheme_evidence());
        f.untouched();
        check(f.slot.result(f.token)->error() == (overflow ? TransportError::response_too_large : TransportError::io_failure));
        check(f.slot.abandon(f.token) && !f.slot.start(4,0,10) && !f.slot.begin_cleanup(f.token,f.evidence));
      }
    }
  }},
  {"B11 terminal rejects callback writes", [] {
    Fixture f; check(f.slot.collect(f.token,{payload.data(),1})); f.complete();
    check(!f.slot.collect(f.token,{payload.data()+1,3})); f.close();
    check(f.publish() && f.response.body_size == 1 && f.caller[0] == 1 && f.caller[1] == 9);
  }},
  {"B12 pending or inflight prevents reclamation", [] {
    for(bool pending : {false,true}) {
      Fixture f; f.complete(); f.evidence.set_callbacks(pending, !pending);
      check(!f.slot.begin_cleanup(f.token,f.evidence) && !f.evidence.observation());
      check(f.slot.finalize(f.token,Cleanup::unknown) && f.slot.abandon(f.token));
      check(!f.slot.release(f.token) && !f.slot.start(4,0,10)); f.untouched();
      f.evidence.set_callbacks(false, false); f.close();
      check(f.slot.start(4,0,10).has_value());
    }
  }},
  {"B13 stale generation and exhaustion", [] {
    PrivateAttemptStorage<4,2> slot;
    const auto first = slot.start(4,0,10).value();
    auto first_evidence = slot.cleanup_evidence(first).value();
    check(slot.complete(first,1,TransportError::none,204,true) && slot.begin_cleanup(first,first_evidence));
    check(first_evidence.record_close(BackendCloseResult::succeeded));
    first_evidence.observe_retirement();
    check(slot.observe_close(first,first_evidence) && slot.release(first) && slot.finalize(first,Cleanup::acknowledged));
    check(slot.abandon(first));
    const auto second = slot.start(4,0,10).value(); check(first != second);
    check(!slot.collect(first,{payload.data(),4}) && !slot.complete(first,1,TransportError::none,200,true));
    check(!slot.release(first) && !slot.abandon(first) && !slot.result(first));
    check(!slot.cleanup_evidence(first));
    Bytes caller = sentinel;
    TransportResponse response{999,999};
    const auto untouched = [&] {
      check(caller == sentinel && response.http_status == 999 && response.body_size == 999);
    };
    auto second_evidence = slot.cleanup_evidence(second).value();
    check(slot.collect(second,{payload.data(),4}) && slot.complete(second,1,TransportError::none,429,true));
    check(!slot.begin_cleanup(second,first_evidence) && !slot.observe_close(second,first_evidence));
    const auto copied_stale = first_evidence;
    check(!slot.begin_cleanup(second,copied_stale) && !slot.observe_close(second,copied_stale));
    check(!slot.release(second) && !slot.publish(second,{caller.data(),4},response)); untouched();
    check(slot.begin_cleanup(second,second_evidence));
    // The stale ACK uses the current token and arrives after valid admission.
    check(!slot.observe_close(second,first_evidence) && !slot.release(second));
    check(!slot.observe_close(second,copied_stale));
    check(!slot.publish(second,{caller.data(),4},response)); untouched();
    check(second_evidence.record_close(BackendCloseResult::succeeded));
    second_evidence.observe_retirement();
    check(slot.observe_close(second,second_evidence) && slot.release(second));
    check(!slot.publish(second,{caller.data(),4},response)); untouched();
    check(slot.finalize(second,Cleanup::acknowledged));
    check(slot.publish(second,{caller.data(),4},response) && caller == payload &&
          response.http_status == 429 && response.body_size == 4);
    caller = sentinel; response = {999,999};
    check(!slot.publish(second,{caller.data(),4},response)); untouched();
    check(first == 1 && second == 2 && !slot.start(4,0,10) && !slot.start(4,0,10));
    check(slot.result(second)->finalized() && slot.result(second)->error() == TransportError::none);
  }},
  {"B14 late retirement cannot republish", [] {
    Fixture f; check(f.slot.collect(f.token,{payload.data(),4})); f.complete();
    f.evidence.set_callbacks(false, true);
    check(!f.slot.begin_cleanup(f.token,f.evidence) && f.slot.finalize(f.token,Cleanup::unknown));
    check(!f.publish()); f.untouched(); f.evidence.set_callbacks(false, false); f.close();
    check(!f.publish() && !f.slot.result(f.token)->scheme_evidence() &&
          f.slot.result(f.token)->error() == TransportError::io_failure);
    f.untouched(); check(!f.slot.start(4,0,10) && f.slot.abandon(f.token));
    check(f.slot.start(4,0,10).has_value());
  }},
};
}
int main() {
  unsigned passed = 0;
  for (const auto& test : tests) {
    try { test.second(); ++passed; std::cout << "PASS " << test.first << '\n'; }
    catch (const std::exception& e) { std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; return 1; }
  }
  std::cout << "Private attempt storage: " << passed << '/' << sizeof(tests)/sizeof(tests[0]) << " PASS\n";
}
