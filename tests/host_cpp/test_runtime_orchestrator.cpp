#include <array>
#include <cassert>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "wfrac_client/runtime_orchestrator.hpp"
#include "wfrac_protocol/base64.hpp"
#include "wfrac_protocol/crc16.hpp"

namespace {
using namespace wfrac_client;
namespace dm = wfrac_device_model;
using TE = wfrac_transport::TransportError;

struct Clock final : IMonotonicClock {
  uint64_t value = 0;
  uint64_t now_ms() override { return value; }
};
struct WallTime final : wfrac_api::ITimeProvider {
  wfrac_api::TimeSample sample{5000000000LL, wfrac_api::TimeQuality::estimated};
  std::size_t calls = 0;
  wfrac_api::TimeSample now() override { ++calls; return sample; }
};

std::string observation(bool on, bool corrupt = false, bool segmented = false,
                        const std::string& identity_field = {}) {
  std::vector<uint8_t> raw(segmented ? 46U : 42U, 0);
  auto crc = wfrac_protocol::crc16_ccitt(raw.data(), 19U);
  raw[19] = static_cast<uint8_t>(crc);
  raw[20] = static_cast<uint8_t>(crc >> 8);
  raw[23] = on ? 0x09U : 0x08U;
  raw[24] = 2;
  raw[25] = 47;
  raw[26] = 154;
  if (segmented) { raw[39] = 1; raw[40] = 0xFF; raw[41] = 0xFF; raw[42] = 0xFF; raw[43] = 0xFF; }
  const auto end = raw.size() - 2;
  crc = wfrac_protocol::crc16_ccitt(raw.data() + 21, end - 21);
  raw[end] = static_cast<uint8_t>(crc) ^ (corrupt ? 1U : 0U);
  raw[end + 1] = static_cast<uint8_t>(crc >> 8);
  std::array<uint8_t, 128> encoded{};
  std::size_t size = 0;
  assert(wfrac_protocol::base64_encode({raw.data(), raw.size()}, {encoded.data(), encoded.size()}, &size) ==
         wfrac_protocol::Base64Error::none);
  return "{\"command\":\"getAirconStat\",\"result\":0,\"contents\":{" + identity_field +
      (identity_field.empty() ? "" : ",") + "\"airconStat\":\"" +
      std::string(reinterpret_cast<char*>(encoded.data()), size) + "\"}}";
}
const char* accepted = "{\"command\":\"setAirconStat\",\"result\":0}";
struct Reply {
  std::string path;
  TE error;
  std::string body;
  int status = 200;
  bool oversized = false;
};
struct Transport final : wfrac_transport::ITransport {
  std::vector<Reply> script;
  std::vector<wfrac_transport::TransportScheme> schemes;
  std::vector<std::string> bodies;
  std::function<void()> hook;
  const char* expected_host = nullptr;
  uint16_t expected_port = 0;
  std::size_t calls = 0;
  TE perform(const wfrac_transport::TransportRequest& request, wfrac_transport::MutableByteView out,
             wfrac_transport::TransportResponse* response) override {
    assert(calls < script.size());
    const auto& reply = script[calls++];
    assert(reply.path == request.path);
    assert(request.timeout_ms == 1000U);
    if (expected_host) {
      assert(std::strcmp(request.endpoint.host, expected_host) == 0);
      assert(request.endpoint.port == expected_port);
    }
    schemes.push_back(request.endpoint.scheme);
    bodies.emplace_back(reinterpret_cast<const char*>(request.body.data), request.body.size);
    if (hook) hook();
    *response = {};
    if (reply.error != TE::none) return reply.error;
    assert(reply.body.size() <= out.size);
    std::memcpy(out.data, reply.body.data(), reply.body.size());
    response->body_size = reply.oversized ? out.size + 1U : reply.body.size();
    response->http_status = reply.status;
    return TE::none;
  }
  void read(std::string body, TE error = TE::none) {
    script.push_back({"/beaver/command/getAirconStat", error, std::move(body)});
  }
  void write(TE error = TE::none) { script.push_back({"/beaver/command/setAirconStat", error, accepted}); }
};
struct Fixture {
  Clock clock;
  WallTime wall;
  Transport transport;
  dm::DeviceState state{};
  wfrac_transport::SchemeCache cache{};
  std::array<uint8_t, 1024> request{}, response{};
  std::array<uint8_t, 256> short_request{};
  std::array<uint8_t, 128> scratch{}, raw{}, control{};
  RuntimeOrchestrator runtime;
  RuntimePolicy policy{100, 10, 20, 15, 80, 60, 2, 2, 2, 2};  // Synthetic test policy only.
  RuntimeBindings bindings(bool short_request_buffer = false) {
    const auto request_view = short_request_buffer
        ? wfrac_protocol::MutableByteView{short_request.data(), short_request.size()}
        : wfrac_protocol::MutableByteView{request.data(), request.size()};
    return {{"1.0", "synthetic-device", "synthetic-operator"}, "synthetic-aircon", &wall, &clock,
        {"example.invalid", 51443, 1000}, &cache, &transport, &state,
        {request_view, {response.data(), response.size()},
         {scratch.data(), scratch.size()}, {raw.data(), raw.size()}}, {control.data(), control.size()}};
  }
  void init(bool short_request_buffer = false) {
    assert(runtime.initialize(bindings(short_request_buffer), policy) == RuntimeError::none);
  }
  void baseline(bool on = false) {
    transport.read(observation(on));
    assert(runtime.step().outcome == RuntimeOutcome::observation);
    assert(state.availability == dm::AvailabilityState::available);
  }
  void power(bool on) {
    assert(runtime.enqueue(dm::SetPowerIntent{on ? dm::PowerState::on : dm::PowerState::off}) == RuntimeError::none);
  }
};

void validation_and_queue() {
  Fixture f;
  assert(f.runtime.step().error == RuntimeError::invalid_argument);
  auto b = f.bindings();
  b.clock = nullptr;
  assert(f.runtime.initialize(b, f.policy) == RuntimeError::invalid_argument);
  b = f.bindings(); b.control_raw = b.buffers.raw_aircon_stat;
  assert(f.runtime.initialize(b, f.policy) == RuntimeError::invalid_argument);
  auto p = f.policy; p.poll_interval_ms = 0;
  assert(f.runtime.initialize(f.bindings(), p) == RuntimeError::invalid_argument);
  p = f.policy; p.queue_capacity = 5;
  assert(f.runtime.initialize(f.bindings(), p) == RuntimeError::invalid_argument);
  f.init();
  assert(f.runtime.initialize(f.bindings(), f.policy) == RuntimeError::busy);
  assert(f.runtime.enqueue(dm::SetPowerIntent{dm::PowerState::unknown}) == RuntimeError::invalid_argument);
  assert(f.runtime.enqueue(dm::SetTargetTemperatureIntent{2323}) == RuntimeError::invalid_argument);
  f.power(true);
  assert(f.runtime.enqueue(dm::SetModeIntent{dm::HvacMode::heat}) == RuntimeError::none);
  assert(f.runtime.enqueue(dm::SetFanIntent{dm::FanSetting::speed3}) == RuntimeError::queue_full);
  assert(!f.state.desired.fan.has_value());
  f.power(false);  // Coalesce queued field without growing the bounded queue.
  assert(f.runtime.queued_commands() == 2 && f.state.desired.power == dm::PowerState::off);
  f.baseline(false);
  assert(f.runtime.step().action == RuntimeAction::discard_satisfied);
  assert(f.runtime.queued_commands() == 1 && f.transport.calls == 1);
}

void serialization_and_superseding() {
  Fixture f; f.init(); f.baseline(); f.power(true);
  f.transport.write();
  assert(f.runtime.step().outcome == RuntimeOutcome::accepted);
  assert(f.state.observed.value.power == dm::PowerState::off);
  f.power(false);  // New desired must survive older pending convergence.
  assert(f.runtime.step().action == RuntimeAction::idle);
  f.clock.value = 20;
  f.transport.read(observation(true, false, true));  // Different frame size becomes next baseline.
  auto r = f.runtime.step();
  assert(r.outcome == RuntimeOutcome::confirmed && r.verification.validated_raw_aircon_stat_size == 46);
  assert(f.state.desired.power == dm::PowerState::off && !f.runtime.verifying());
  f.transport.write();
  assert(f.runtime.step().outcome == RuntimeOutcome::accepted);
  assert(std::get<dm::SetPowerIntent>(*f.state.pending.intent).value == dm::PowerState::off);
  f.clock.value = 40;
  f.transport.read(observation(false));
  assert(f.runtime.step().outcome == RuntimeOutcome::confirmed);
  assert(!f.state.desired.power.has_value() && f.transport.calls == 5);
  // These tests establish module observation convergence, never physical actuation.
}

void verification_and_deadlines() {
  Fixture f; f.init(); f.baseline(); f.power(true); f.transport.write();
  assert(f.runtime.step().outcome == RuntimeOutcome::accepted);
  f.clock.value = 20; f.transport.read(observation(false));
  assert(f.runtime.step().outcome == RuntimeOutcome::verifying);
  f.clock.value = 34;
  assert(f.runtime.step().action == RuntimeAction::idle);
  f.clock.value = 35; f.transport.read(observation(false));
  assert(f.runtime.step().outcome == RuntimeOutcome::not_confirmed);
  assert(!f.state.pending.intent.has_value() && f.state.desired.power == dm::PowerState::on);
  assert(f.runtime.step().action == RuntimeAction::idle); // Never auto-resend desired.

  Fixture expired; expired.init(); expired.baseline(); expired.power(true); expired.transport.write();
  assert(expired.runtime.step().outcome == RuntimeOutcome::accepted);
  expired.clock.value = 80;
  assert(expired.runtime.step().action == RuntimeAction::expire_command);
  assert(!expired.state.pending.intent.has_value() && expired.transport.calls == 2);
  Fixture elapsed; elapsed.init(); elapsed.baseline(); elapsed.power(true); elapsed.transport.write();
  elapsed.transport.hook = [&] { elapsed.clock.value = 80; };
  assert(elapsed.runtime.step().outcome == RuntimeOutcome::timed_out);
  assert(!elapsed.runtime.verifying() && !elapsed.state.pending.intent.has_value());
  Fixture late; late.init(); late.baseline(); late.power(true); late.transport.write();
  assert(late.runtime.step().outcome == RuntimeOutcome::accepted);
  late.clock.value = 20; late.transport.read(observation(true));
  late.transport.hook = [&] { late.clock.value = 80; };
  assert(late.runtime.step().outcome == RuntimeOutcome::timed_out);
  assert(late.state.observed.value.power == dm::PowerState::on && !late.runtime.verifying());
}

void retry_availability_and_safety() {
  Fixture f; f.init(); f.transport.read("", TE::timeout);
  assert(f.runtime.step().poll_retry_scheduled);
  assert(f.state.availability == dm::AvailabilityState::unknown);
  f.clock.value = 9; assert(f.runtime.step().action == RuntimeAction::idle);
  f.clock.value = 10; f.transport.read("", TE::connection_failure);
  assert(!f.runtime.step().poll_retry_scheduled);
  assert(f.state.availability == dm::AvailabilityState::unavailable);
  f.clock.value = 109; assert(f.runtime.step().action == RuntimeAction::idle);
  f.clock.value = 110; f.baseline();
  assert(f.transport.calls == 3);

  for (auto error : {TE::tls_failure, TE::tls_identity_failure, TE::response_too_large, TE::invalid_argument}) {
    Fixture tls; tls.init(); tls.transport.read("", error);
    assert(!tls.runtime.step().poll_retry_scheduled);
    assert(tls.transport.calls == 1 && tls.transport.schemes[0] == wfrac_transport::TransportScheme::https);
  }
  Fixture write; write.init(); write.baseline(); write.power(true); write.transport.write(TE::timeout);
  assert(write.runtime.step().outcome == RuntimeOutcome::failed);
  assert(write.runtime.queued_commands() == 0 && !write.state.pending.intent.has_value());
  assert(write.runtime.step().action == RuntimeAction::idle && write.transport.calls == 2);
  assert(write.state.availability == dm::AvailabilityState::available); // Write alone not read evidence.

  Fixture read; read.init(); read.baseline(); read.power(true); read.transport.write();
  assert(read.runtime.step().outcome == RuntimeOutcome::accepted);
  read.clock.value = 20; read.transport.read("", TE::timeout);
  assert(read.runtime.step().outcome == RuntimeOutcome::failed);
  assert(!read.runtime.verifying() && !read.state.pending.intent.has_value());
  read.clock.value = 35; assert(read.runtime.step().action == RuntimeAction::idle);

  Fixture bad; bad.init(); bad.transport.read(observation(true, true));
  assert(bad.runtime.step().response_error == wfrac_api::ApiResponseError::crc_mismatch);
  assert(!bad.state.observed.has_value);

  Fixture fallback; fallback.init();
  fallback.transport.read("", TE::scheme_mismatch);
  fallback.transport.read(observation(false));
  assert(fallback.runtime.step().outcome == RuntimeOutcome::observation);
  assert(fallback.transport.calls == 2 && fallback.wall.calls == 1);
  assert(fallback.transport.bodies[0] == fallback.transport.bodies[1]);
  assert(fallback.transport.schemes[0] == wfrac_transport::TransportScheme::https &&
         fallback.transport.schemes[1] == wfrac_transport::TransportScheme::http);
  fallback.power(true); fallback.transport.write();
  assert(fallback.runtime.step().outcome == RuntimeOutcome::accepted);
  assert(fallback.transport.schemes[2] == wfrac_transport::TransportScheme::http);
}

void response_identity_is_optional_but_bound_to_request() {
  Fixture matching; matching.init();
  matching.transport.read(observation(false, false, false, "\"airconId\":\"synthetic-aircon\""));
  assert(matching.runtime.step().outcome == RuntimeOutcome::observation);
  assert(matching.state.observed.has_value && matching.transport.calls == 1U);

  Fixture escaped; escaped.init();
  escaped.transport.read(observation(false, false, false, "\"airconId\":\"\\u0073ynthetic-aircon\""));
  assert(escaped.runtime.step().outcome == RuntimeOutcome::observation);
  assert(escaped.state.observed.has_value && escaped.transport.calls == 1U);

  Fixture mismatch; mismatch.init(); mismatch.baseline(true);
  mismatch.transport.read(observation(true, false, false, "\"airconId\":\"other-aircon\""));
  mismatch.clock.value = 100;
  const auto mismatch_report = mismatch.runtime.step();
  assert(mismatch_report.error == RuntimeError::response_identity_mismatch);
  assert(mismatch_report.outcome == RuntimeOutcome::failed && !mismatch_report.poll_retry_scheduled);
  assert(mismatch.state.observed.has_value && mismatch.state.observed.value.power == dm::PowerState::on &&
         mismatch.state.availability == dm::AvailabilityState::available);
  assert(mismatch.transport.calls == 2U);

  Fixture malformed; malformed.init();
  malformed.transport.read(observation(false, false, false, "\"airconId\":\"\\uD800\""));
  const auto malformed_report = malformed.runtime.step();
  assert(malformed_report.response_error != wfrac_api::ApiResponseError::none);
  assert(!malformed.state.observed.has_value && malformed.transport.calls == 1U);

  Fixture oversized; oversized.init(true);
  oversized.transport.read(observation(false, false, false,
      "\"airconId\":\"" + std::string(300U, 'x') + "\""));
  const auto oversized_report = oversized.runtime.step();
  assert(oversized_report.response_error == wfrac_api::ApiResponseError::output_too_small);
  assert(!oversized.state.observed.has_value && oversized.transport.calls == 1U);
}

void time_baseline_and_reentrancy() {
  Fixture f; f.init(); f.wall.sample = {};
  assert(f.runtime.step().request_error == wfrac_api::ApiRequestError::time_unavailable);
  assert(f.transport.calls == 0 && f.state.availability == dm::AvailabilityState::unknown);
  f.wall.sample = {5000000000LL, wfrac_api::TimeQuality::trusted};
  f.clock.value = 100; f.baseline();
  assert(f.transport.bodies[0].find("5000000000") != std::string::npos);
  f.power(true); f.clock.value = 161;
  assert(f.runtime.step().action == RuntimeAction::idle); // Stale baseline waits for due poll.
  f.clock.value = 200; f.transport.read(observation(false));
  assert(f.runtime.step().action == RuntimeAction::poll);
  f.transport.write();
  f.transport.hook = [&] {
    assert(f.runtime.step().error == RuntimeError::busy);
    assert(f.runtime.enqueue(dm::SetPowerIntent{dm::PowerState::off}) == RuntimeError::busy);
  };
  assert(f.runtime.step().outcome == RuntimeOutcome::accepted);
  f.clock.value = 199;
  assert(f.runtime.step().error == RuntimeError::clock_regressed);
  f.clock.value = 300;
  assert(f.runtime.step().error == RuntimeError::clock_regressed); // Latched, no invented recovery.

  Fixture max; max.clock.value = std::numeric_limits<uint64_t>::max() - 5;
  max.init(); max.baseline(); max.power(true); max.transport.write();
  assert(max.runtime.step().outcome == RuntimeOutcome::accepted);
  max.clock.value = std::numeric_limits<uint64_t>::max();
  assert(max.runtime.step().outcome == RuntimeOutcome::timed_out); // No deadline wrap.
}
using Knowledge = wfrac_transport::SchemeKnowledge;
using Scheme = wfrac_transport::TransportScheme;
using Action = RuntimeAction;
using Outcome = RuntimeOutcome;
using Error = RuntimeError;

constexpr char bootstrap_path[] = "/beaver/command/getDeviceInfo";
constexpr char status_path[] = "/beaver/command/getAirconStat";
constexpr char write_path[] = "/beaver/command/setAirconStat";
constexpr char bootstrap_body[] = R"({"apiVer":"1.0","command":"getDeviceInfo","deviceId":"device","operatorId":"client","timestamp":5000000000})";
constexpr char status_body[] = R"({"apiVer":"1.0","command":"getAirconStat","deviceId":"device","operatorId":"client","timestamp":5000000000,"contents":{"airconId":"ac"}})";
constexpr char write_v1[] = R"({"apiVer":"1.0","command":"setAirconStat","deviceId":"device","operatorId":"client","timestamp":5000000000,"contents":{"airconId":"ac","airconStat":"AAADAAD/AAAAAAAAAAAAAAAAAf/////pgQAACQIvmgAAAAAAAAAAAAAAAAH/////eVo="}})";
constexpr char write_v2[] = R"({"apiVer":"2.0","command":"setAirconStat","deviceId":"device","operatorId":"mac","timestamp":5000000000,"opemode":0,"contents":{"airconId":"ac","airconStat":"AAADAAD/AAAAAAAAAAAAAAAAAf/////pgQAACQIvmgAAAAAAAAAAAAAAAAH/////eVo="}})";
constexpr char bootstrap_ok[] = R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"ac","macAddress":"mac"}})";
constexpr char bootstrap_no_mac[] = R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"ac"}})";
const dm::SetPowerIntent power_on{dm::PowerState::on};
const dm::SetPowerIntent power_off{dm::PowerState::off};

void assert_same_state(const dm::DeviceState& actual, const dm::DeviceState& expected) {
  assert(actual.observed.has_value == expected.observed.has_value);
  const auto& a = actual.observed.value;
  const auto& b = expected.observed.value;
  assert(a.power == b.power && a.mode == b.mode && a.fan == b.fan &&
         a.target_temperature_centi_celsius == b.target_temperature_centi_celsius &&
         a.controller_room_temperature_centi_celsius == b.controller_room_temperature_centi_celsius);
  assert(actual.desired.power == expected.desired.power && actual.desired.mode == expected.desired.mode &&
         actual.desired.fan == expected.desired.fan &&
         actual.desired.target_temperature_centi_celsius == expected.desired.target_temperature_centi_celsius);
  assert(actual.pending.phase == expected.pending.phase &&
         actual.pending.intent.has_value() == expected.pending.intent.has_value());
  if (expected.pending.intent) {
    std::visit([&](const auto& intent) {
      const auto* value = std::get_if<std::decay_t<decltype(intent)>>(&*actual.pending.intent);
      assert(value && value->value == intent.value);
    }, *expected.pending.intent);
  }
  assert(actual.availability == expected.availability);
}

std::string profiled_status(bool on = false, const char* version = "142", const char* identity = "ac") {
  auto body = observation(on, false, false, identity ? std::string("\"airconId\":\"") + identity + "\"" : "");
  if (version) body.insert(body.size() - 2U,
      std::string(",\"firmType\":\"WF-RAC\",\"wireless\":{\"firmVer\":\"010\"},\"mcu\":{\"firmVer\":\"") + version + "\"}");
  return body;
}

struct ProfileFixture : Fixture {
  ProfiledDeviceBinding binding;
  std::array<uint8_t, 32> identity{}, mac{}, status_id{}, firm{}, wireless{}, mcu{};
  ClientEndpoint endpoint{"example.invalid", 51443, 1000};
  const char* device;
  const char* client;
  explicit ProfileFixture(const char* host = "example.invalid", uint16_t port = 51443,
                          const char* device_id = "device", const char* client_id = "client")
      : device(device_id), client(client_id) {
    endpoint.host = host;
    endpoint.port = port;
    transport.expected_host = host;
    transport.expected_port = port;
    rebind();
  }
  void rebind() {
    assert(binding.initialize({endpoint.host, endpoint.port}, device, client,
        {identity.data(), identity.size()}, {mac.data(), mac.size()}));
  }
  ProfiledRuntimeBindings profile_bindings() {
    return {&binding, &wall, &clock, endpoint, &cache, &transport, &state,
        {{request.data(), request.size()}, {response.data(), response.size()},
         {{status_id.data(), status_id.size()}, {scratch.data(), scratch.size()}, {raw.data(), raw.size()},
          {firm.data(), firm.size()}, {wireless.data(), wireless.size()}, {mcu.data(), mcu.size()}}},
        {control.data(), control.size()}};
  }
  void init_profiled(Knowledge scheme = Knowledge::https_confirmed) {
    cache.knowledge = scheme;
    assert(runtime.initialize_profiled(profile_bindings(), policy) == Error::none);
    assert(wall.calls == 0U && transport.calls == 0U);
  }
  void bootstrap(const char* body = bootstrap_ok, const char* expected = bootstrap_body) {
    transport.script.push_back({bootstrap_path, TE::none, body});
    const auto previous = binding.identity_generation();
    const auto r = runtime.step();
    assert(r.action == Action::bootstrap && r.outcome == Outcome::accepted && r.error == Error::none);
    assert(binding.bootstrapped() && binding.identity_generation() != previous);
    assert(!state.observed.has_value && state.availability == dm::AvailabilityState::unknown);
    assert(transport.bodies.back() == expected);
  }
  void poll_profile(const std::string& body) {
    transport.read(body);
    const auto r = runtime.step();
    assert(r.action == Action::poll && r.outcome == Outcome::observation);
  }
  void begin_write() {
    power(true);
    transport.write();
    const auto r = runtime.step();
    assert(r.action == Action::write && r.outcome == Outcome::accepted && runtime.verifying());
    assert(!runtime.queued_commands() && state.pending.phase == dm::PendingCommandPhase::verifying);
    assert(state.observed.value.power == dm::PowerState::off);
  }
};

void profiled_admission_and_bootstrap() {
  ProfileFixture f;
  for (std::size_t slot = 0; slot < 9; ++slot) {
    auto b = f.profile_bindings();
    wfrac_protocol::MutableByteView reply{b.buffers.response.data, b.buffers.response.size};
    auto& s = b.buffers.scratch;
    wfrac_protocol::MutableByteView* spans[] = {
        &b.buffers.request, &reply, &s.status_id, &s.base64, &s.raw, &s.firm, &s.wireless, &s.mcu, &b.control_raw};
    for (const auto bad : {wfrac_protocol::MutableByteView{}, wfrac_protocol::MutableByteView{spans[slot]->data, 0},
                          wfrac_protocol::MutableByteView{spans[slot]->data, std::numeric_limits<std::size_t>::max()},
                          *spans[(slot + 1) % 9]}) {
      const auto original = *spans[slot];
      *spans[slot] = bad;
      b.buffers.response = {reply.data, reply.size};
      assert(f.runtime.initialize_profiled(b, f.policy) == Error::invalid_argument);
      *spans[slot] = original;
    }
  }
  auto b = f.profile_bindings();
  b.binding = nullptr;
  assert(f.runtime.initialize_profiled(b, f.policy) == Error::invalid_argument);
  auto p = f.policy;
  p.queue_capacity = 5;
  assert(f.runtime.initialize_profiled(f.profile_bindings(), p) == Error::invalid_argument);
  f.cache.knowledge = static_cast<Knowledge>(99);
  assert(f.runtime.initialize_profiled(f.profile_bindings(), f.policy) == Error::invalid_argument);
  f.cache.knowledge = Knowledge::unknown;
  f.state.desired.power = dm::PowerState::on;
  assert(f.runtime.initialize_profiled(f.profile_bindings(), f.policy) == Error::state_conflict);
  f.state = {};
  f.state.pending = {power_on, dm::PendingCommandPhase::sent};
  assert(f.runtime.initialize_profiled(f.profile_bindings(), f.policy) == Error::state_conflict);
  f.state = {};
  f.request.fill(0xA5);
  const auto request = f.request;
  f.init_profiled(Knowledge::unknown);
  assert(f.runtime.initialize(f.bindings(), f.policy) == Error::busy);
  assert(f.runtime.initialize_profiled(f.profile_bindings(), f.policy) == Error::busy);
  assert(f.runtime.enqueue(power_on) == Error::bootstrap_required && f.request == request);
  assert(f.wall.calls == 0U && f.transport.calls == 0U && !f.state.desired.power);
  f.transport.script.push_back({bootstrap_path, TE::scheme_mismatch, ""});
  f.bootstrap(bootstrap_no_mac);
  assert(f.wall.calls == 1U && f.transport.calls == 2U && f.cache.knowledge == Knowledge::http_confirmed);
  assert(f.transport.schemes[0] == Scheme::https && f.transport.schemes[1] == Scheme::http);
  assert(f.transport.bodies[0] == bootstrap_body && f.transport.bodies[1] == bootstrap_body);
  f.poll_profile(profiled_status());

  struct Case { Reply reply; BindingError error; };
  const Case cases[] = {
      {{bootstrap_path, TE::tls_identity_failure, ""}, BindingError::transport},
      {{bootstrap_path, TE::tls_failure, ""}, BindingError::transport},
      {{bootstrap_path, TE::timeout, ""}, BindingError::transport},
      {{bootstrap_path, TE::none, bootstrap_ok, 503}, BindingError::http},
      {{bootstrap_path, TE::none, bootstrap_ok, 200, true}, BindingError::capacity},
      {{bootstrap_path, TE::none, R"({"command":"getDeviceInfo","result":1,"contents":{}})"}, BindingError::result},
      {{bootstrap_path, TE::none, R"({"command":"getDeviceInfo","result":0})"}, BindingError::envelope},
      {{bootstrap_path, TE::none, R"({"command":"getDeviceInfo","result":0,"contents":{}})"}, BindingError::parser}};
  for (const auto& test : cases) {
    ProfileFixture denied;
    denied.init_profiled(Knowledge::unknown);
    denied.transport.script.push_back(test.reply);
    const auto r = denied.runtime.step();
    assert(r.action == Action::bootstrap && r.outcome == Outcome::failed &&
           r.error == Error::profiled_lifecycle_fault && r.binding_error == test.error &&
           r.transport_error == test.reply.error);
    assert(!denied.binding.bootstrapped() && !denied.state.observed.has_value);
    assert(denied.runtime.step().error == Error::profiled_lifecycle_fault);
    assert(denied.runtime.enqueue(power_on) == Error::profiled_lifecycle_fault);
    assert(denied.transport.calls == 1U && denied.wall.calls == 1U);
  }
  ProfileFixture wrong_endpoint;
  wrong_endpoint.endpoint.port++;
  wrong_endpoint.init_profiled();
  const auto r = wrong_endpoint.runtime.step();
  assert(r.action == Action::bootstrap && r.binding_error == BindingError::endpoint_mismatch);
  assert(wrong_endpoint.runtime.step().error == Error::profiled_lifecycle_fault);
  assert(wrong_endpoint.wall.calls == 0U && wrong_endpoint.transport.calls == 0U);
  ProfileFixture known;
  known.init_profiled(Knowledge::https_confirmed);
  known.transport.script.push_back({bootstrap_path, TE::scheme_mismatch, ""});
  assert(known.runtime.step().transport_error == TE::scheme_mismatch);
  assert(known.runtime.step().error == Error::profiled_lifecycle_fault &&
         known.transport.calls == 1U && known.cache.knowledge == Knowledge::https_confirmed);
}

void profiled_control_and_deadline() {
  for (const bool v2 : {false, true}) {
    ProfileFixture f;
    f.init_profiled(v2 ? Knowledge::https_confirmed : Knowledge::http_confirmed);
    f.bootstrap(v2 ? bootstrap_ok : bootstrap_no_mac);
    f.poll_profile(profiled_status(false, v2 ? "142" : "131"));
    f.begin_write();
    assert(f.transport.bodies[1] == status_body && f.transport.bodies[2] == (v2 ? write_v2 : write_v1));
    assert(f.binding.profile() == wfrac_api::AccountProfile::unknown);
    f.power(false);
    f.clock.value = 19;
    assert(f.runtime.step().action == Action::idle);
    f.clock.value = 20;
    f.transport.read(profiled_status(false));
    assert(f.runtime.step().outcome == Outcome::verifying);
    f.clock.value = 35;
    f.transport.read(profiled_status(true));
    const auto r = f.runtime.step();
    assert(r.action == Action::readback && r.outcome == Outcome::confirmed &&
           r.profiled_verification.validated_raw_size == 42U);
    assert(f.state.observed.value.power == dm::PowerState::on && f.state.desired.power == dm::PowerState::off);
    assert(f.state.availability == dm::AvailabilityState::available && !f.state.pending.intent);
    assert(f.transport.bodies[3] == status_body && f.transport.bodies[4] == status_body && f.wall.calls == 5U);
    for (auto scheme : f.transport.schemes) assert(scheme == (v2 ? Scheme::https : Scheme::http));
    if (!v2) {
      assert(f.binding.profile() == wfrac_api::AccountProfile::v2);
      assert(f.runtime.step().action == Action::idle && f.runtime.queued_commands() == 1U);
      assert(f.transport.calls == 5U);
    }
  }
  for (const bool late : {false, true}) {
    ProfileFixture f;
    f.init_profiled();
    f.bootstrap();
    f.poll_profile(profiled_status());
    f.begin_write();
    f.clock.value = late ? 20 : 80;
    if (late) {
      f.transport.read(profiled_status(true));
      f.transport.hook = [&] { f.clock.value = 80; };
    }
    const auto r = f.runtime.step();
    assert(r.outcome == Outcome::timed_out && r.action == (late ? Action::readback : Action::expire_command));
    assert(!f.runtime.verifying() && !f.state.pending.intent && f.runtime.queued_commands() == 0U);
    assert(f.state.observed.value.power == (late ? dm::PowerState::on : dm::PowerState::off));
    assert(f.runtime.step().action == Action::idle && f.transport.calls == (late ? 4U : 3U));
  }
}

void profiled_status_and_recovery() {
  auto good = profiled_status();
  auto bad_base64 = good;
  bad_base64[bad_base64.find("\"airconStat\":\"") + 14U] = '!';
  auto bad_command = good;
  bad_command[bad_command.find("\"airconStat\":\"") + 14U] = 'B';
  auto bad_metadata = good;
  bad_metadata.replace(bad_metadata.find("\"142\""), 5U, "null");
  auto duplicate = good;
  duplicate.insert(duplicate.size() - 2U, R"(,"mcu":{})");
  struct Case { Reply reply; BindingError error; bool retired = false; };
  const Case cases[] = {
      {{status_path, TE::none, ""}, BindingError::envelope},
      {{status_path, TE::none, "{"}, BindingError::envelope},
      {{status_path, TE::none, accepted}, BindingError::envelope},
      {{status_path, TE::none, R"({"command":"getAirconStat","result":0})"}, BindingError::envelope},
      {{status_path, TE::none, R"({"command":"getAirconStat","result":1,"contents":{}})"}, BindingError::result},
      {{status_path, TE::none, good, 503}, BindingError::http},
      {{status_path, TE::none, good, 200, true}, BindingError::capacity},
      {{status_path, TE::none, profiled_status(false, "142", nullptr)}, BindingError::identity},
      {{status_path, TE::none, profiled_status(false, "142", "a")}, BindingError::identity, true},
      {{status_path, TE::none, profiled_status(false, "142", "acx")}, BindingError::identity, true},
      {{status_path, TE::none, bad_base64}, BindingError::parser},
      {{status_path, TE::none, bad_command}, BindingError::parser},
      {{status_path, TE::none, observation(false, true, false, R"("airconId":"ac")")}, BindingError::parser},
      {{status_path, TE::none, bad_metadata}, BindingError::parser},
      {{status_path, TE::none, duplicate}, BindingError::parser},
      {{status_path, TE::tls_identity_failure, ""}, BindingError::transport},
      {{status_path, TE::scheme_mismatch, ""}, BindingError::transport}};
  for (const auto& test : cases) {
    ProfileFixture f;
    f.init_profiled();
    f.bootstrap();
    f.poll_profile(good);
    const auto epoch = f.binding.identity_generation();
    f.power(true);
    const auto pending_poll_state = f.state;
    f.clock.value = 100;
    f.transport.script.push_back(test.reply);
    const auto r = f.runtime.step();
    assert(r.action == Action::poll && r.outcome == Outcome::failed && r.binding_error == test.error &&
           r.transport_error == test.reply.error && !r.poll_retry_scheduled);
    assert(r.error == (test.retired ? Error::profiled_lifecycle_fault : Error::none));
    assert(f.binding.profile() == wfrac_api::AccountProfile::unknown &&
           f.binding.bootstrapped() == !test.retired && (f.binding.identity_generation() != epoch) == test.retired);
    assert(f.state.observed.has_value == !test.retired && !f.state.pending.intent);
    assert(f.state.desired.power.has_value() == !test.retired && f.runtime.queued_commands() == (test.retired ? 0U : 1U));
    assert(f.state.availability == (test.retired ? dm::AvailabilityState::unknown : dm::AvailabilityState::available));
    if (test.retired) assert_same_state(f.state, {});
    else assert_same_state(f.state, pending_poll_state);
    assert(f.runtime.step().action == Action::idle && f.transport.calls == 3U && f.wall.calls == 3U);
  }
  for (std::size_t slot = 0; slot <= 6; ++slot) {
    ProfileFixture f;
    auto b = f.profile_bindings();
    auto& s = b.buffers.scratch;
    s.status_id.size = 3; s.base64.size = 57; s.raw.size = 42;
    s.firm.size = 7; s.wireless.size = 4; s.mcu.size = 4;
    wfrac_protocol::MutableByteView* spans[] = {&s.status_id, &s.base64, &s.raw, &s.firm, &s.wireless, &s.mcu};
    if (slot != 6) --spans[slot]->size;
    assert(f.runtime.initialize_profiled(b, f.policy) == Error::none);
    f.bootstrap();
    f.transport.read(good);
    const auto r = f.runtime.step();
    assert(r.binding_error == (slot == 6 ? BindingError::none : BindingError::capacity));
    assert(r.outcome == (slot == 6 ? Outcome::observation : Outcome::failed));
    assert(f.state.observed.has_value == (slot == 6) && f.transport.calls == 2U);
  }
  ProfileFixture f;
  f.init_profiled();
  f.bootstrap(bootstrap_no_mac);
  f.power(true);
  f.wall.sample.quality = wfrac_api::TimeQuality::unavailable;
  assert(f.runtime.step().binding_error == BindingError::request && f.transport.calls == 1U);
  f.wall.sample.quality = wfrac_api::TimeQuality::estimated;
  f.clock.value = 100;
  f.transport.read("", TE::timeout);
  assert(f.runtime.step().poll_retry_scheduled && f.state.availability == dm::AvailabilityState::unknown);
  f.clock.value = 109;
  assert(f.runtime.step().action == Action::idle);
  f.clock.value = 110;
  f.transport.read("", TE::connection_failure);
  assert(!f.runtime.step().poll_retry_scheduled && f.state.availability == dm::AvailabilityState::unavailable);
  f.clock.value = 210;
  f.poll_profile(profiled_status(false, nullptr));
  assert(f.binding.profile() == wfrac_api::AccountProfile::unknown && f.state.availability == dm::AvailabilityState::available);
  assert(f.runtime.step().action == Action::idle && f.runtime.queued_commands() == 1U);
  f.clock.value = 310;
  f.poll_profile(good);
  assert(f.runtime.step().action == Action::idle && f.runtime.queued_commands() == 1U);
  f.clock.value = 410;
  f.poll_profile(profiled_status(false, "131"));
  f.transport.write();
  assert(f.runtime.step().outcome == Outcome::accepted && f.transport.bodies.back() == write_v1);
}

void profiled_faults_and_reentrancy() {
  for (int change = 0; change < 8; ++change) {
    ProfileFixture f;
    f.init_profiled();
    f.bootstrap();
    f.poll_profile(profiled_status());
    f.begin_write();
    f.power(false);
    if (change == 0) f.binding.reset();
    if (change == 1) f.rebind();
    if (change == 2) assert(f.binding.adopt_bootstrap({f.endpoint.host, f.endpoint.port}, TE::timeout, 0, {}, 0) == BindingError::transport);
    if (change == 3) f.cache.knowledge = Knowledge::http_confirmed;
    if (change == 4) f.cache.knowledge = Knowledge::unknown;
    if (change == 5) f.state.pending = {power_off, dm::PendingCommandPhase::verifying};
    if (change == 6) {
      f.clock.value = 1;
      assert(f.runtime.step().action == Action::idle);
      f.clock.value = 0;
    }
    if (change == 7) assert(f.binding.initialize({"replacement.invalid", 51444}, "device", "client",
        {f.identity.data(), f.identity.size()}, {f.mac.data(), f.mac.size()}));
    const auto prior = f.state;
    const auto r = f.runtime.step();
    assert(r.error == (change == 5 ? Error::state_conflict : change == 6 ? Error::clock_regressed : Error::profiled_lifecycle_fault));
    assert(f.runtime.queued_commands() == 0U && !f.runtime.verifying());
    assert(f.state.pending.intent.has_value() == (change == 5));
    assert(f.state.observed.has_value == (change == 5) && f.state.desired.power.has_value() == (change == 5));
    if (change == 5) assert_same_state(f.state, prior);
    else assert_same_state(f.state, {});
    assert(f.runtime.enqueue(power_on) == Error::profiled_lifecycle_fault);
    assert(f.runtime.step().error == Error::profiled_lifecycle_fault && f.transport.calls == 3U && f.wall.calls == 3U);
  }
  ProfileFixture a, b("second.invalid", 51444, "device2", "client2");
  a.init_profiled(Knowledge::http_confirmed);
  b.init_profiled();
  a.bootstrap();
  b.bootstrap(R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"ac2","macAddress":"mac2"}})",
      R"({"apiVer":"1.0","command":"getDeviceInfo","deviceId":"device2","operatorId":"client2","timestamp":5000000000})");
  a.poll_profile(profiled_status());
  b.poll_profile(profiled_status(false, "142", "ac2"));
  a.begin_write();
  b.transport.hook = [&] {
    assert(b.runtime.step().error == Error::busy);
    assert(b.runtime.enqueue(power_off) == Error::busy);
  };
  b.begin_write();
  assert(b.transport.bodies.back() ==
      R"({"apiVer":"2.0","command":"setAirconStat","deviceId":"device2","operatorId":"mac2","timestamp":5000000000,"opemode":0,"contents":{"airconId":"ac2","airconStat":"AAADAAD/AAAAAAAAAAAAAAAAAf/////pgQAACQIvmgAAAAAAAAAAAAAAAAH/////eVo="}})");
  const auto b_epoch = b.binding.identity_generation();
  const auto b_state = b.state;
  const auto b_request = b.request;
  a.cache.knowledge = Knowledge::https_confirmed;
  assert(a.runtime.enqueue(power_off) == Error::profiled_lifecycle_fault);
  assert(b.runtime.verifying() && b.state.desired.power == dm::PowerState::on && b.transport.calls == 3U);
  assert_same_state(b.state, b_state);
  assert(b.request == b_request && b.binding.identity_generation() == b_epoch &&
         b.binding.bootstrapped() && b.binding.profile() == wfrac_api::AccountProfile::unknown);
  b.clock.value = 20;
  b.transport.read(profiled_status(true, "142", "ac2"));
  assert(b.runtime.step().outcome == Outcome::confirmed);
  assert(!b.runtime.verifying() && b.state.observed.value.power == dm::PowerState::on &&
         b.cache.knowledge == Knowledge::https_confirmed && b.binding.identity_generation() == b_epoch &&
         a.transport.calls == 3U && b.transport.calls == 4U && b.runtime.queued_commands() == 0U);
  assert(b.transport.bodies.back() ==
      R"({"apiVer":"1.0","command":"getAirconStat","deviceId":"device2","operatorId":"client2","timestamp":5000000000,"contents":{"airconId":"ac2"}})");

  for (const bool replaced_identity : {false, true}) {
    ProfileFixture f;
    f.init_profiled();
    f.bootstrap();
    f.poll_profile(profiled_status());
    f.power(true);
    if (replaced_identity) {
      const std::string replacement = R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"replacement","macAddress":"new"}})";
      assert(f.binding.adopt_bootstrap({f.endpoint.host, f.endpoint.port}, TE::none, 200,
          {reinterpret_cast<const uint8_t*>(replacement.data()), replacement.size()}, replacement.size()) == BindingError::none);
    } else {
      f.cache.knowledge = Knowledge::unknown;
    }
    const auto epoch = f.binding.identity_generation();
    const auto old_request = f.request;
    assert(f.runtime.step().error == Error::profiled_lifecycle_fault);
    assert(f.runtime.enqueue(power_on) == Error::profiled_lifecycle_fault);
    assert_same_state(f.state, {});
    assert(f.binding.bootstrapped() && f.binding.identity_generation() == epoch && f.request == old_request);
    assert(f.runtime.queued_commands() == 0U && f.wall.calls == 2U && f.transport.calls == 2U);
  }
}

void profiled_write_and_readback_failures() {
  using V = ControlVerificationOutcome;
  struct Case { Reply reply; V verification; BindingError binding; };
  const Case writes[] = {
      {{write_path, TE::timeout, ""}, V::write_transport_failure, BindingError::none},
      {{write_path, TE::tls_identity_failure, ""}, V::write_transport_failure, BindingError::none},
      {{write_path, TE::tls_failure, ""}, V::write_transport_failure, BindingError::none},
      {{write_path, TE::scheme_mismatch, ""}, V::write_transport_failure, BindingError::none},
      {{write_path, TE::none, accepted, 503}, V::write_response_failure, BindingError::http},
      {{write_path, TE::none, accepted, 200, true}, V::write_response_failure, BindingError::capacity},
      {{write_path, TE::none, ""}, V::write_response_failure, BindingError::envelope},
      {{write_path, TE::none, R"({"command":"setAirconStat","result":1})"}, V::write_rejected, BindingError::result}};
  for (const auto& test : writes) {
    ProfileFixture f;
    f.init_profiled();
    f.bootstrap();
    f.poll_profile(profiled_status());
    const auto epoch = f.binding.identity_generation();
    f.power(true);
    f.transport.script.push_back(test.reply);
    const auto r = f.runtime.step();
    assert(r.action == Action::write && r.outcome == Outcome::failed &&
           r.profiled_verification.outcome == test.verification && r.binding_error == test.binding &&
           r.transport_error == test.reply.error);
    assert(f.binding.identity_generation() == epoch && f.binding.bootstrapped() &&
           f.binding.admit_write({f.endpoint.host, f.endpoint.port}) == BindingError::invalid_binding);
    assert(!f.runtime.verifying() && !f.state.pending.intent && f.runtime.queued_commands() == 0U);
    assert(f.state.observed.value.power == dm::PowerState::off && f.state.desired.power == dm::PowerState::on &&
           f.state.availability == dm::AvailabilityState::available);
    assert(f.runtime.step().action == Action::idle && f.transport.calls == 3U && f.wall.calls == 3U);
  }
  const Case reads[] = {
      {{status_path, TE::timeout, ""}, V::readback_transport_failure, BindingError::transport},
      {{status_path, TE::none, profiled_status(true), 403}, V::readback_response_failure, BindingError::http},
      {{status_path, TE::none, profiled_status(true, "142", nullptr)}, V::readback_identity_mismatch, BindingError::identity},
      {{status_path, TE::none, profiled_status(true, "142", "other")}, V::readback_identity_mismatch, BindingError::identity}};
  for (const auto& test : reads) {
    ProfileFixture f;
    f.init_profiled();
    f.bootstrap();
    f.poll_profile(profiled_status());
    f.begin_write();
    f.clock.value = 20;
    f.transport.script.push_back(test.reply);
    const auto r = f.runtime.step();
    assert(r.action == Action::readback && r.outcome == Outcome::failed &&
           r.profiled_verification.outcome == test.verification && r.binding_error == test.binding &&
           r.profiled_verification.validated_raw_size == 0U && r.transport_error == test.reply.error);
    assert(!f.runtime.verifying() && !f.state.pending.intent && f.runtime.queued_commands() == 0U);
    assert(f.state.observed.has_value == f.binding.bootstrapped());
    assert(f.runtime.step().action == Action::idle && f.transport.calls == 4U && f.wall.calls == 4U);
  }
  for (const bool stale : {false, true}) {
    ProfileFixture f;
    f.init_profiled();
    f.bootstrap();
    f.poll_profile(profiled_status());
    f.power(true);
    if (stale) {
      f.clock.value = 61;
      assert(f.runtime.step().action == Action::idle);
    } else {
      f.raw[19] ^= 1U;
      assert(f.runtime.step().mapping_error == dm::ProtocolRequestMappingError::invalid_receive_baseline);
    }
    assert(f.runtime.queued_commands() == 1U && f.transport.calls == 2U);
    f.clock.value = 100;
    f.poll_profile(profiled_status());
    f.transport.write();
    assert(f.runtime.step().outcome == Outcome::accepted && f.transport.calls == 4U);
  }
}

void profiled_queue_and_local_failures() {
  ProfileFixture queued;
  queued.init_profiled();
  queued.bootstrap();
  assert(queued.runtime.enqueue(dm::SetPowerIntent{dm::PowerState::unknown}) == Error::invalid_argument);
  queued.power(true);
  assert(queued.runtime.enqueue(dm::SetModeIntent{dm::HvacMode::heat}) == Error::none);
  assert(queued.runtime.enqueue(dm::SetFanIntent{dm::FanSetting::speed3}) == Error::queue_full);
  queued.power(false);
  assert(queued.runtime.queued_commands() == 2U && !queued.state.desired.fan &&
         queued.state.desired.power == dm::PowerState::off && queued.transport.calls == 1U &&
         queued.wall.calls == 1U);
  queued.poll_profile(profiled_status());
  assert(queued.runtime.step().action == Action::discard_satisfied && queued.runtime.queued_commands() == 1U &&
         !queued.state.desired.power && queued.transport.calls == 2U);

  for (const bool mapping_failure : {false, true}) {
    ProfileFixture f;
    auto b = f.profile_bindings();
    if (mapping_failure) b.control_raw.size = 1U;
    assert(f.runtime.initialize_profiled(b, f.policy) == Error::none);
    f.bootstrap();
    f.poll_profile(profiled_status());
    f.power(true);
    if (!mapping_failure) f.wall.sample.quality = wfrac_api::TimeQuality::unavailable;
    const auto epoch = f.binding.identity_generation();
    const auto r = f.runtime.step();
    assert(r.action == Action::write && r.outcome == Outcome::failed);
    if (mapping_failure) assert(r.mapping_error != dm::ProtocolRequestMappingError::none);
    else assert(r.profiled_verification.outcome == ControlVerificationOutcome::write_request_failure &&
                r.binding_error == BindingError::request);
    assert(f.runtime.queued_commands() == 0U && !f.runtime.verifying() && !f.state.pending.intent);
    assert(f.binding.profile() == wfrac_api::AccountProfile::v2 && f.binding.identity_generation() == epoch &&
           f.state.desired.power == dm::PowerState::on && f.state.observed.value.power == dm::PowerState::off &&
           f.state.availability == dm::AvailabilityState::available);
    assert(f.runtime.step().action == Action::idle && f.transport.calls == 2U &&
           f.wall.calls == (mapping_failure ? 2U : 3U));
  }
  ProfileFixture max;
  max.clock.value = std::numeric_limits<uint64_t>::max() - 5U;
  max.init_profiled();
  max.bootstrap();
  max.poll_profile(profiled_status());
  max.begin_write();
  max.clock.value = std::numeric_limits<uint64_t>::max();
  assert(max.runtime.step().outcome == Outcome::timed_out && max.transport.calls == 3U);
  assert(!max.runtime.verifying() && !max.state.pending.intent);

  ProfileFixture exhausted;
  exhausted.policy.max_readback_attempts = 1U;
  exhausted.init_profiled();
  exhausted.bootstrap();
  exhausted.poll_profile(profiled_status());
  exhausted.begin_write();
  exhausted.clock.value = 20;
  exhausted.transport.read(profiled_status());
  assert(exhausted.runtime.step().outcome == Outcome::not_confirmed);
  assert(!exhausted.runtime.verifying() && !exhausted.state.pending.intent &&
         exhausted.state.desired.power == dm::PowerState::on && exhausted.state.observed.value.power == dm::PowerState::off);
  assert(exhausted.runtime.step().action == Action::idle && exhausted.transport.calls == 4U);

  ProfileFixture late_write;
  late_write.init_profiled();
  late_write.bootstrap();
  late_write.poll_profile(profiled_status());
  late_write.power(true);
  late_write.transport.write();
  late_write.transport.hook = [&] { late_write.clock.value = 80U; };
  const auto late = late_write.runtime.step();
  assert(late.action == Action::write && late.outcome == Outcome::timed_out &&
         late.profiled_verification.outcome == ControlVerificationOutcome::accepted);
  assert(!late_write.runtime.verifying() && !late_write.state.pending.intent &&
         late_write.state.observed.value.power == dm::PowerState::off);
  assert(late_write.runtime.step().action == Action::idle && late_write.transport.calls == 3U);
}
}  // namespace

int main() {
  validation_and_queue();
  serialization_and_superseding();
  verification_and_deadlines();
  retry_availability_and_safety();
  response_identity_is_optional_but_bound_to_request();
  time_baseline_and_reentrancy();
  profiled_admission_and_bootstrap();
  profiled_control_and_deadline();
  profiled_status_and_recovery();
  profiled_faults_and_reentrancy();
  profiled_write_and_readback_failures();
  profiled_queue_and_local_failures();
}
