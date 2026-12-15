#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "wfrac_client/control_verification.hpp"
#include "wfrac_client/profiled_device_binding.hpp"
#include "wfrac_protocol/base64.hpp"
#include "wfrac_protocol/crc16.hpp"

namespace {

struct Step {
  wfrac_transport::TransportError error = wfrac_transport::TransportError::none;
  const char* body = nullptr;
  int http = 200;
  bool oversized = false;
  const char* expected_request = nullptr;
  wfrac_transport::TransportScheme expected_scheme{};
  const char* expected_host = nullptr;
  uint16_t expected_port = 0;
};

class ScriptedTransport final : public wfrac_transport::ITransport {
 public:
  ScriptedTransport(std::vector<Step> steps, const wfrac_device_model::DeviceState* state)
      : steps_(std::move(steps)), state_(state) {}

  wfrac_transport::TransportError perform(const wfrac_transport::TransportRequest& request,
                                           wfrac_transport::MutableByteView output,
                                           wfrac_transport::TransportResponse* response) override {
    assert(calls_ < steps_.size());
    assert(state_ != nullptr && state_->pending.intent.has_value());
    if (calls_ == 0U) {
      assert(state_->pending.phase == wfrac_device_model::PendingCommandPhase::sent);
      assert(std::strcmp(request.path, "/beaver/command/setAirconStat") == 0);
    } else {
      assert(state_->pending.phase == wfrac_device_model::PendingCommandPhase::verifying);
      assert(std::strcmp(request.path, "/beaver/command/getAirconStat") == 0);
    }
    const Step& step = steps_[calls_++];
    if (step.expected_host) {
      assert(std::strcmp(request.endpoint.host, step.expected_host) == 0);
      assert(request.endpoint.port == step.expected_port);
    }
    if (step.expected_request) {
      assert(std::string(reinterpret_cast<const char*>(request.body.data), request.body.size) == step.expected_request);
      assert(request.endpoint.scheme == step.expected_scheme);
    }
    if (step.error != wfrac_transport::TransportError::none) return step.error;
    const std::size_t body_size = std::strlen(step.body);
    assert(body_size <= output.size);
    std::memcpy(output.data, step.body, body_size);
    response->http_status = step.http;
    response->body_size = step.oversized ? output.size + 1U : body_size;
    return wfrac_transport::TransportError::none;
  }

  std::size_t calls() const { return calls_; }

 private:
  std::vector<Step> steps_;
  const wfrac_device_model::DeviceState* state_ = nullptr;
  std::size_t calls_ = 0U;
};

class FakeTimeProvider final : public wfrac_api::ITimeProvider {
 public:
  wfrac_api::TimeSample now() override {
    ++calls;
    return {1700000000, quality};
  }

  std::size_t calls = 0U;
  wfrac_api::TimeQuality quality = wfrac_api::TimeQuality::trusted;
};

std::array<uint8_t, 42> make_frame(bool power_on) {
  std::array<uint8_t, 42> raw{};
  raw[18] = 0U;
  const uint16_t command_crc = wfrac_protocol::crc16_ccitt(raw.data(), 19U);
  raw[19] = static_cast<uint8_t>(command_crc & 0xFFU);
  raw[20] = static_cast<uint8_t>(command_crc >> 8U);
  raw[23] = power_on ? 0x09U : 0x08U;
  raw[24] = 0x02U;
  raw[25] = 47U;
  raw[26] = 154U;
  raw[39] = 0U;
  const uint16_t receive_crc = wfrac_protocol::crc16_ccitt(raw.data() + 21U, 19U);
  raw[40] = static_cast<uint8_t>(receive_crc & 0xFFU);
  raw[41] = static_cast<uint8_t>(receive_crc >> 8U);
  return raw;
}

std::string get_response(const std::array<uint8_t, 42>& raw, const char* aircon_id = nullptr) {
  std::array<uint8_t, 56> encoded{};
  std::size_t encoded_size = 0U;
  assert(wfrac_protocol::base64_encode({raw.data(), raw.size()}, {encoded.data(), encoded.size()}, &encoded_size) ==
         wfrac_protocol::Base64Error::none);
  return std::string("{\"command\":\"getAirconStat\",\"result\":0,\"contents\":{") +
         (aircon_id == nullptr ? "" : std::string("\"airconId\":\"") + aircon_id + "\",") +
         "\"airconStat\":\"" +
         std::string(reinterpret_cast<const char*>(encoded.data()), encoded_size) + "\"}}";
}

struct Fixture {
  std::array<uint8_t, 512> request{};
  std::array<uint8_t, 256> short_request{};
  std::array<uint8_t, 512> response{};
  std::array<uint8_t, 128> scratch{};
  std::array<uint8_t, 42> parsed_raw{};
  wfrac_client::PostWriteVerificationBuffers buffers{
      {request.data(), request.size()}, {response.data(), response.size()},
      {scratch.data(), scratch.size()}, {parsed_raw.data(), parsed_raw.size()}};
};

wfrac_client::ControlVerificationOutcome begin(
    const std::array<uint8_t, 42>& raw, FakeTimeProvider* time, ScriptedTransport* transport,
    wfrac_device_model::DeviceState* state, wfrac_client::PostWriteVerificationSession* session,
    wfrac_client::ControlVerificationReport* report, Fixture* fixture, std::size_t max_readbacks,
    wfrac_device_model::CommandIntent intent =
        wfrac_device_model::SetPowerIntent{wfrac_device_model::PowerState::on}) {
  const wfrac_api::ApiClientContext context{"1.0", "synthetic-device", "synthetic-operator"};
  const wfrac_client::ClientEndpoint endpoint{"example.invalid", 51443U, 1000U};
  wfrac_transport::SchemeCache cache{wfrac_transport::SchemeKnowledge::http_confirmed};
  return wfrac_client::begin_set_aircon_stat_verification(
      intent, {raw.data(), raw.size()}, context,
      "synthetic-aircon", time, endpoint, &cache, transport, {max_readbacks}, fixture->buffers, state, session,
      report);
}

wfrac_client::ControlVerificationOutcome readback(
    FakeTimeProvider* time, ScriptedTransport* transport, wfrac_device_model::DeviceState* state,
    wfrac_client::PostWriteVerificationSession* session, wfrac_client::ControlVerificationReport* report,
    Fixture* fixture) {
  const wfrac_api::ApiClientContext context{"1.0", "synthetic-device", "synthetic-operator"};
  const wfrac_client::ClientEndpoint endpoint{"example.invalid", 51443U, 1000U};
  wfrac_transport::SchemeCache cache{wfrac_transport::SchemeKnowledge::http_confirmed};
  return wfrac_client::perform_post_write_readback(context, "synthetic-aircon", time, endpoint, &cache, transport,
                                                    fixture->buffers, state, session, report);
}

void assert_session_preserved(const wfrac_client::PostWriteVerificationSession& actual,
                              const wfrac_client::PostWriteVerificationSession& expected) {
  assert(actual.readback_attempts == expected.readback_attempts &&
         actual.max_readback_attempts == expected.max_readback_attempts &&
         actual.write_accepted == expected.write_accepted &&
         actual.conflicting_observation_seen == expected.conflicting_observation_seen);
}

// These snapshots contain the original power-on pending command.
void assert_state_preserved(const wfrac_device_model::DeviceState& actual,
                            const wfrac_device_model::DeviceState& expected) {
  assert(actual.pending.phase == expected.pending.phase &&
         actual.pending.intent.has_value() == expected.pending.intent.has_value());
  if (actual.pending.intent) {
    assert(actual.pending.intent->index() == expected.pending.intent->index());
    std::visit([&](const auto& value) {
      using T = std::decay_t<decltype(value)>;
      assert(value.value == std::get<T>(*expected.pending.intent).value);
    }, *actual.pending.intent);
  }
  assert(actual.desired.power == expected.desired.power && actual.desired.mode == expected.desired.mode &&
         actual.desired.fan == expected.desired.fan &&
         actual.desired.target_temperature_centi_celsius == expected.desired.target_temperature_centi_celsius);
  assert(actual.observed.has_value == expected.observed.has_value &&
         actual.observed.value.power == expected.observed.value.power &&
         actual.observed.value.mode == expected.observed.value.mode &&
         actual.observed.value.fan == expected.observed.value.fan &&
         actual.observed.value.target_temperature_centi_celsius ==
             expected.observed.value.target_temperature_centi_celsius &&
         actual.observed.value.controller_room_temperature_centi_celsius ==
             expected.observed.value.controller_room_temperature_centi_celsius &&
         actual.availability == expected.availability);
}

void assert_profiled_session_preserved(const wfrac_client::ProfiledVerificationSession& actual,
                                       const wfrac_client::ProfiledVerificationSession& expected) {
  assert(actual.binding == expected.binding && actual.state == expected.state && actual.cache == expected.cache &&
         actual.endpoint.port == expected.endpoint.port && actual.generation == expected.generation &&
         actual.scheme == expected.scheme && actual.attempts == expected.attempts && actual.limit == expected.limit);
  assert((actual.endpoint.host == nullptr) == (expected.endpoint.host == nullptr));
  if (actual.endpoint.host) assert(std::strcmp(actual.endpoint.host, expected.endpoint.host) == 0);
}

}  // namespace

int main() {
  {
    using namespace wfrac_client;
    using namespace wfrac_transport;
    using Outcome = ControlVerificationOutcome;
    constexpr auto exhausted = std::numeric_limits<uint64_t>::max();
    static_assert(binding_detail::next_generation(exhausted - 1U) == exhausted);
    static_assert(binding_detail::next_generation(exhausted) == exhausted);
    const auto raw = make_frame(true);
    const std::string bootstrap = R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"ac","macAddress":"mac"}})";
    auto status = get_response(raw, "ac");
    status.insert(status.size() - 2U, R"(,"firmType":"WF-RAC","mcu":{"firmVer":"142"})");
    auto view = [](const std::string& s) {
      return wfrac_protocol::ByteView{reinterpret_cast<const uint8_t*>(s.data()), s.size()};
    };
    std::array<uint8_t, 512> request{}, response{};
    std::array<uint8_t, 64> encoded{};
    std::array<uint8_t, 42> decoded{};
    std::array<uint8_t, 16> id{}, mac{}, status_id{}, firm{}, wireless{}, mcu{};
    ProfiledVerificationBuffers buffers{{request.data(), request.size()}, {response.data(), response.size()},
        {{status_id.data(), status_id.size()}, {encoded.data(), encoded.size()}, {decoded.data(), decoded.size()},
         {firm.data(), firm.size()}, {wireless.data(), wireless.size()}, {mcu.data(), mcu.size()}}};
    const ClientEndpoint endpoint{"synthetic.invalid", 51443, 1000};
    const BindingEndpoint target{endpoint.host, endpoint.port};
    for (auto scheme : {SchemeKnowledge::http_confirmed, SchemeKnowledge::https_confirmed}) {
      ProfiledDeviceBinding binding;
      assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
      assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
      const auto generation = binding.identity_generation();
      auto selected_status = status;
      if (scheme == SchemeKnowledge::http_confirmed) selected_status.replace(selected_status.find("142"), 3U, "131");
      assert(binding.adopt_status(target, TransportError::none, 200, view(selected_status), selected_status.size(), buffers.scratch) == BindingError::none);
      const bool v2 = scheme == SchemeKnowledge::https_confirmed;
      const auto expected_profile = v2 ? wfrac_api::AccountProfile::v2 : wfrac_api::AccountProfile::v1;
      assert(binding.identity_generation() == generation && binding.profile() == expected_profile);
      wfrac_device_model::DeviceState state{}, unrelated{};
      const char* read_golden = R"({"apiVer":"1.0","command":"getAirconStat","deviceId":"device","operatorId":"client","timestamp":1700000000,"contents":{"airconId":"ac"}})";
      const char* set_golden = v2
          ? R"({"apiVer":"2.0","command":"setAirconStat","deviceId":"device","operatorId":"mac","timestamp":1700000000,"opemode":0,"contents":{"airconId":"ac","airconStat":"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAJAi+aAAAAAAAAAAAAAAAAABwq"}})"
          : R"({"apiVer":"1.0","command":"setAirconStat","deviceId":"device","operatorId":"client","timestamp":1700000000,"contents":{"airconId":"ac","airconStat":"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAJAi+aAAAAAAAAAAAAAAAAABwq"}})";
      SchemeCache cache{scheme}, wrong_cache{scheme};
      const auto expected_scheme = select_scheme(cache);
      ScriptedTransport transport({{{}, R"({"command":"setAirconStat","result":0})", 200, false, set_golden, expected_scheme},
                                   {{}, selected_status.c_str(), 200, false, read_golden, expected_scheme}}, &state);
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(wfrac_device_model::SetPowerIntent{wfrac_device_model::PowerState::on},
          {raw.data(), raw.size()}, binding, &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::accepted);
      assert(binding.profile() == wfrac_api::AccountProfile::unknown && binding.identity_generation() == generation);
      ProfiledDeviceBinding other_binding;
      const ClientEndpoint other_endpoint{"other.invalid", endpoint.port, endpoint.timeout_ms};
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, wrong_cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, unrelated, session, report) == Outcome::invalid_argument);
      assert(perform_profiled_post_write_readback(other_binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(perform_profiled_post_write_readback(binding, &time, other_endpoint, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(session.attempts == 0U && session.generation == generation);
      assert(state.pending.phase == wfrac_device_model::PendingCommandPhase::verifying);
      assert(!state.observed.has_value && !unrelated.observed.has_value && !unrelated.pending.intent);
      assert(transport.calls() == 1U && time.calls == 1U && session.binding == &binding);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport, buffers, state, session, report) ==
             Outcome::confirmed);
      assert(transport.calls() == 2U && session.binding == nullptr && report.validated_raw_size == raw.size());
      assert(binding.profile() == expected_profile);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport, buffers, state, session, report) ==
             Outcome::invalid_argument);
      assert(transport.calls() == 2U);
    }
    ProfiledDeviceBinding binding;
    assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
    assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
    const auto restore = [&] {
      assert(binding.adopt_status(target, TransportError::none, 200, view(status), status.size(), buffers.scratch) == BindingError::none);
    };
    const wfrac_device_model::SetPowerIntent intent{wfrac_device_model::PowerState::on};
    constexpr char accepted[] = R"({"command":"setAirconStat","result":0})";
    {
      restore();
      wfrac_device_model::DeviceState state{};
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      ScriptedTransport transport({{{}, accepted}, {{}, status.c_str()}}, &state);
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::accepted);
      restore();
      const auto saved_session = session;
      const auto saved_state = state;
      request.fill(0xA5);
      const auto saved_request = request;
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::state_error);
      assert(session.binding == saved_session.binding && session.state == saved_session.state &&
             session.cache == saved_session.cache && session.endpoint.host == saved_session.endpoint.host &&
             session.endpoint.port == saved_session.endpoint.port && session.generation == saved_session.generation &&
             session.scheme == saved_session.scheme && session.attempts == saved_session.attempts &&
             session.limit == saved_session.limit);
      assert_state_preserved(state, saved_state);
      assert(request == saved_request && time.calls == 1U && transport.calls() == 1U);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::confirmed);
    }
    {
      const std::string no_mac = R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"ac"}})";
      assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
      assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(no_mac), no_mac.size()) == BindingError::none);
      auto v1 = status;
      v1.replace(v1.find("142"), 3U, "131");
      assert(binding.adopt_status(target, TransportError::none, 200, view(v1), v1.size(), buffers.scratch) == BindingError::none);
      wfrac_device_model::DeviceState state{};
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      ScriptedTransport transport({{{}, accepted}, {{}, status.c_str()}}, &state);
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::accepted);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::confirmed);
      assert(binding.bootstrapped() && binding.profile() == wfrac_api::AccountProfile::v2);
      const auto saved_state = state;
      const auto saved_session = session;
      const auto epoch = binding.identity_generation();
      assert(state.observed.has_value && state.observed.value.power == wfrac_device_model::PowerState::on);
      assert(binding.admit_write(target) == BindingError::invalid_binding);
      request.fill(0xA5);
      const auto saved_request = request;
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::invalid_argument);
      assert(request == saved_request && time.calls == 2U && transport.calls() == 2U && !session.binding);
      assert(report.error == BindingError::invalid_binding && report.validated_raw_size == 0U &&
             binding.identity_generation() == epoch && binding.bootstrapped() &&
             binding.profile() == wfrac_api::AccountProfile::v2);
      assert_state_preserved(state, saved_state);
      assert_profiled_session_preserved(session, saved_session);
    }
    {
      std::array<uint8_t, 512> req2{}, resp2{};
      std::array<uint8_t, 64> enc2{};
      std::array<uint8_t, 42> raw2{};
      std::array<uint8_t, 16> id2{}, mac2{}, sid2{}, firm2{}, wireless2{}, mcu2{};
      ProfiledVerificationBuffers other{{req2.data(), req2.size()}, {resp2.data(), resp2.size()},
          {{sid2.data(), sid2.size()}, {enc2.data(), enc2.size()}, {raw2.data(), raw2.size()},
           {firm2.data(), firm2.size()}, {wireless2.data(), wireless2.size()}, {mcu2.data(), mcu2.size()}}};
      ProfiledDeviceBinding second;
      const ClientEndpoint endpoint2{"other.invalid", 51444, 1000};
      const BindingEndpoint target2{endpoint2.host, endpoint2.port};
      const std::string bootstrap2 = R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"other","macAddress":"mac2"}})";
      auto status2 = get_response(raw, "other");
      status2.insert(status2.size() - 2U, R"(,"firmType":"WF-RAC","mcu":{"firmVer":"142"})");
      assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
      assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
      restore();
      assert(second.initialize(target2, "device2", "client2", {id2.data(), id2.size()}, {mac2.data(), mac2.size()}));
      assert(second.adopt_bootstrap(target2, TransportError::none, 200, view(bootstrap2), bootstrap2.size()) == BindingError::none);
      assert(second.adopt_status(target2, TransportError::none, 200, view(status2), status2.size(), other.scratch) == BindingError::none);
      const char* set2 = R"({"apiVer":"2.0","command":"setAirconStat","deviceId":"device2","operatorId":"mac2","timestamp":1700000000,"opemode":0,"contents":{"airconId":"other","airconStat":"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAJAi+aAAAAAAAAAAAAAAAAABwq"}})";
      const char* read2 = R"({"apiVer":"1.0","command":"getAirconStat","deviceId":"device2","operatorId":"client2","timestamp":1700000000,"contents":{"airconId":"other"}})";
      wfrac_device_model::DeviceState first_state{}, second_state{};
      SchemeCache first_cache{SchemeKnowledge::http_confirmed}, second_cache{SchemeKnowledge::https_confirmed};
      const char* set1 = R"({"apiVer":"2.0","command":"setAirconStat","deviceId":"device","operatorId":"mac","timestamp":1700000000,"opemode":0,"contents":{"airconId":"ac","airconStat":"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAJAi+aAAAAAAAAAAAAAAAAABwq"}})";
      ScriptedTransport first_transport({{{}, accepted, 200, false, set1, select_scheme(first_cache),
                                          "synthetic.invalid", 51443}}, &first_state);
      ScriptedTransport second_transport({{{}, accepted, 200, false, set2, select_scheme(second_cache),
                                           "other.invalid", 51444},
                                          {{}, status2.c_str(), 200, false, read2, select_scheme(second_cache),
                                           "other.invalid", 51444}}, &second_state);
      FakeTimeProvider first_time, second_time;
      ProfiledVerificationSession first_session{}, second_session{};
      ProfiledVerificationReport first_report{}, second_report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &first_time, endpoint, first_cache, first_transport, {1}, buffers, first_state, first_session, first_report) == Outcome::accepted);
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, second,
          &second_time, endpoint2, second_cache, second_transport, {1}, other, second_state, second_session, second_report) == Outcome::accepted);
      const auto saved_state = second_state;
      const auto saved_session = second_session;
      const auto saved_epoch = second.identity_generation();
      binding.reset();
      assert(perform_profiled_post_write_readback(binding, &first_time, endpoint, first_cache, first_transport,
          buffers, first_state, first_session, first_report) == Outcome::state_error);
      assert_state_preserved(second_state, saved_state);
      assert_profiled_session_preserved(second_session, saved_session);
      assert(second_session.binding == saved_session.binding && second_session.state == saved_session.state &&
             second_session.cache == saved_session.cache && second_session.generation == saved_session.generation &&
             second_session.scheme == saved_session.scheme && second_session.attempts == saved_session.attempts &&
             second_session.limit == saved_session.limit && second.identity_generation() == saved_epoch &&
             second.profile() == wfrac_api::AccountProfile::unknown);
      assert(second.admit_write(target2) == BindingError::invalid_binding);
      assert(second_cache.knowledge == SchemeKnowledge::https_confirmed && second_time.calls == 1U &&
             second_transport.calls() == 1U);
      assert(perform_profiled_post_write_readback(second, &second_time, endpoint2, second_cache, second_transport,
          other, second_state, second_session, second_report) == Outcome::confirmed);
      assert(second.profile() == wfrac_api::AccountProfile::v2 && second_transport.calls() == 2U &&
             second.admit_write(target2) == BindingError::none &&
             first_transport.calls() == 1U && second_time.calls == 2U);
    }
    for (int refusal = 0; refusal < 7; ++refusal) {
      const std::string no_mac = R"({"command":"getDeviceInfo","result":0,"contents":{"airconId":"ac"}})";
      const auto& info = refusal == 5 ? no_mac : bootstrap;
      assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
      if (refusal != 4)
        assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(info), info.size()) == BindingError::none);
      if (refusal != 4 && refusal != 6) restore();
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({}, &state);
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      if (refusal == 0) cache.knowledge = SchemeKnowledge::unknown;
      if (refusal == 1) cache.knowledge = static_cast<SchemeKnowledge>(99);
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      auto trial_endpoint = endpoint;
      if (refusal == 2) ++trial_endpoint.port;
      if (refusal == 3) trial_endpoint.host = "other.invalid";
      request.fill(0xA5);
      const auto before = request;
      const auto before_state = state;
      const auto before_session = session;
      const auto epoch = binding.identity_generation();
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, trial_endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::invalid_argument);
      assert(time.calls == 0U && transport.calls() == 0U && request == before && !session.binding);
      assert_state_preserved(state, before_state);
      assert_profiled_session_preserved(session, before_session);
      assert(binding.identity_generation() == epoch && report.validated_raw_size == 0U &&
             report.transport_error == TransportError::none);
      assert(report.error == (refusal == 2 || refusal == 3 ? BindingError::endpoint_mismatch :
                              refusal >= 4 ? BindingError::invalid_binding : BindingError::none));
      assert(!state.pending.intent && !state.observed.has_value && !state.desired.power);
      assert(binding.profile() == (refusal == 4 || refusal == 6 ? wfrac_api::AccountProfile::unknown
                                                                 : wfrac_api::AccountProfile::v2));
    }
    const auto unknown_status = get_response(raw, "ac");
    const auto missing_id = get_response(raw);
    const auto wrong_id = get_response(raw, "acx");
    const auto prefix_id = get_response(raw, "a");
    auto invalid64 = status;
    invalid64[invalid64.find("AAAAAAAA")] = '!';
    auto duplicate = status;
    duplicate.insert(duplicate.size() - 2U, R"(,"mcu":{})");
    auto malformed = status;
    malformed.replace(malformed.find("\"WF-RAC\""), 8U, "null");
    auto nonzero = status;
    nonzero.replace(nonzero.find("result\":0"), 9U, "result\":1");
    auto bad_raw = raw;
    bad_raw[19] ^= 1U;
    const auto bad_command_crc = get_response(bad_raw, "ac");
    bad_raw = raw;
    bad_raw[40] ^= 1U;
    const auto bad_receive_crc = get_response(bad_raw, "ac");
    for (const auto step : {Step{{}, unknown_status.c_str()}, Step{{}, missing_id.c_str()},
                             Step{{}, wrong_id.c_str()}, Step{{}, prefix_id.c_str()}, Step{{}, bad_command_crc.c_str()},
                             Step{{}, bad_receive_crc.c_str()}, Step{{}, "{", 503},
                             Step{{}, status.c_str(), 200, true}, Step{TransportError::timeout},
                             Step{{}, ""}, Step{{}, "{"}, Step{{}, nonzero.c_str()}, Step{{}, duplicate.c_str()},
                             Step{{}, malformed.c_str()}, Step{{}, invalid64.c_str()},
                             Step{{}, R"({"command":"getAirconStat","result":0})"},
                             Step{{}, R"({"command":"other","result":0,"contents":{}})"}}) {
      assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
      restore();
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({{{}, accepted}, step}, &state);
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::accepted);
      const auto outcome = perform_profiled_post_write_readback(binding, &time, endpoint, cache,
          transport, buffers, state, session, report);
      const bool converges = step.body == unknown_status.c_str();
      const bool identity = step.body == missing_id.c_str() || step.body == wrong_id.c_str() ||
                            step.body == prefix_id.c_str();
      const auto expected_outcome = converges ? Outcome::confirmed :
          step.error != TransportError::none ? Outcome::readback_transport_failure :
          identity ? Outcome::readback_identity_mismatch : Outcome::readback_response_failure;
      const auto expected_error = converges ? BindingError::none :
          step.error != TransportError::none ? BindingError::transport :
          identity ? BindingError::identity :
          step.http != 200 ? BindingError::http :
          step.oversized ? BindingError::capacity :
          step.body == nonzero.c_str() ? BindingError::result :
          step.body == bad_command_crc.c_str() || step.body == bad_receive_crc.c_str() ||
          step.body == duplicate.c_str() || step.body == malformed.c_str() || step.body == invalid64.c_str()
              ? BindingError::parser : BindingError::envelope;
      assert(outcome == expected_outcome && report.error == expected_error && report.transport_error == step.error);
      assert(state.observed.has_value == converges && report.validated_raw_size == (converges ? raw.size() : 0U));
      assert(transport.calls() == 2U && time.calls == 2U && !session.binding && !state.pending.intent);
      assert(session.attempts == 1U && report.outcome == outcome &&
             state.availability == wfrac_device_model::AvailabilityState::unknown);
      assert(binding.profile() == wfrac_api::AccountProfile::unknown);
      assert(binding.bootstrapped() == (step.body != wrong_id.c_str() && step.body != prefix_id.c_str()));
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(report.validated_raw_size == 0U && transport.calls() == 2U && time.calls == 2U);
    }
    assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
    for (int failure = 0; failure < 6; ++failure) {
      restore();
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({}, &state);
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      auto work = buffers;
      auto outgoing = raw;
      if (failure == 0) work.response.data = nullptr;
      if (failure == 1) work.request.size = 1U;
      if (failure == 2) outgoing[19] ^= 1U;
      if (failure == 3) time.quality = {};
      if (failure == 4) assert(wfrac_device_model::begin_pending_command(intent, &state) ==
                               wfrac_device_model::DeviceStateError::none);
      request.fill(0xA5);
      const auto before = request;
      auto trial_intent = intent;
      if (failure == 5) trial_intent.value = static_cast<wfrac_device_model::PowerState>(99);
      const auto epoch = binding.identity_generation();
      const auto before_state = state;
      const auto before_session = session;
      const auto result = begin_profiled_set_aircon_stat_verification(trial_intent, {outgoing.data(), outgoing.size()},
          binding, &time, endpoint, cache, transport, {1}, work, state, session, report);
      assert(result == (failure == 0 ? Outcome::invalid_argument : failure >= 4 ? Outcome::state_error :
                        Outcome::write_request_failure));
      assert(report.error == (failure >= 1 && failure <= 3 ? BindingError::request : BindingError::none));
      assert(report.transport_error == TransportError::none && report.validated_raw_size == 0U &&
             binding.identity_generation() == epoch && binding.bootstrapped());
      assert_profiled_session_preserved(session, before_session);
      if (failure == 0 || failure >= 4) assert_state_preserved(state, before_state);
      assert(transport.calls() == 0U && !session.binding && !state.observed.has_value);
      assert(binding.profile() == wfrac_api::AccountProfile::v2);
      if (failure == 0 || failure >= 4) assert(time.calls == 0U && request == before && !state.desired.power);
      assert(state.pending.intent.has_value() == (failure == 4));
    }
    auto capacity_status = status;
    capacity_status.insert(capacity_status.size() - 2U, R"(,"wireless":{"firmVer":"123"})");
    for (std::size_t slot = 0; slot <= 6U; ++slot) {
      restore();
      auto work = buffers;
      work.scratch = {{status_id.data(), 3U}, {encoded.data(), 57U}, {decoded.data(), 42U},
                      {firm.data(), 7U}, {wireless.data(), 4U}, {mcu.data(), 4U}};
      const std::array<wfrac_protocol::MutableByteView*, 6> spans{
          &work.scratch.status_id, &work.scratch.base64, &work.scratch.raw,
          &work.scratch.firm, &work.scratch.wireless, &work.scratch.mcu};
      if (slot < spans.size()) --spans[slot]->size;
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({{{}, accepted}, {{}, capacity_status.c_str()}}, &state);
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()},
          binding, &time, endpoint, cache, transport, {1}, work, state, session, report) == Outcome::accepted);
      const bool exact = slot == spans.size();
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          work, state, session, report) == (exact ? Outcome::confirmed : Outcome::readback_response_failure));
      assert(report.error == (exact ? BindingError::none : BindingError::capacity));
      assert(state.observed.has_value == exact && report.validated_raw_size == (exact ? raw.size() : 0U));
      assert(transport.calls() == 2U && !session.binding && !state.pending.intent);
      assert(session.attempts == 1U && time.calls == 2U &&
             state.availability == wfrac_device_model::AvailabilityState::unknown);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          work, state, session, report) == Outcome::invalid_argument);
      assert(report.validated_raw_size == 0U && transport.calls() == 2U && time.calls == 2U);
    }
    const auto mismatch = get_response(make_frame(false), "ac");
    for (bool converges : {false, true}) {
      restore();
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({{{}, accepted}, {{}, mismatch.c_str()}, {{}, status.c_str()}}, &state);
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()},
          binding, &time, endpoint, cache, transport, {converges ? 2U : 1U}, buffers, state, session, report) == Outcome::accepted);
      const wfrac_device_model::SetPowerIntent superseding{wfrac_device_model::PowerState::off};
      assert(wfrac_device_model::stage_desired_intent(superseding, &state) ==
             wfrac_device_model::DeviceStateError::none);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == (converges ? Outcome::verifying : Outcome::not_confirmed));
      assert(state.observed.value.power == wfrac_device_model::PowerState::off && transport.calls() == 2U);
      if (converges) {
        assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
            buffers, state, session, report) == Outcome::confirmed);
        assert(state.observed.value.power == wfrac_device_model::PowerState::on && transport.calls() == 3U);
      }
      assert(state.desired.power == wfrac_device_model::PowerState::off);
      assert(!session.binding && !state.pending.intent);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(transport.calls() == (converges ? 3U : 2U) && report.validated_raw_size == 0U);
    }
    for (const auto step : {Step{TransportError::scheme_mismatch}, Step{TransportError::timeout},
                             Step{TransportError::tls_failure}, Step{TransportError::tls_identity_failure}, Step{{}, accepted, 503},
                             Step{{}, accepted, 200, true}, Step{{}, ""}, Step{{}, "{"},
                             Step{{}, R"({"command":"setAirconStat"})"},
                             Step{{}, R"({"command":"other","result":0})"},
                             Step{{}, R"({"command":"setAirconStat","result":1})"}}) {
      restore();
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({step}, &state);
      SchemeCache cache{SchemeKnowledge::https_confirmed};
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      const auto outcome = begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()},
          binding, &time, endpoint, cache, transport, {1}, buffers, state, session, report);
      const auto expected = step.error != TransportError::none ? Outcome::write_transport_failure :
          step.body[0] == '{' && std::strstr(step.body, "\"result\":1") ? Outcome::write_rejected :
          Outcome::write_response_failure;
      const auto expected_error = step.error != TransportError::none ? BindingError::none :
          step.http != 200 ? BindingError::http : step.oversized ? BindingError::capacity :
          expected == Outcome::write_rejected ? BindingError::result : BindingError::envelope;
      assert(outcome == expected && report.error == expected_error && report.transport_error == step.error &&
             report.validated_raw_size == 0U && transport.calls() == 1U && time.calls == 1U);
      assert(!state.pending.intent && !state.observed.has_value && !session.binding);
      assert(binding.profile() == wfrac_api::AccountProfile::unknown && binding.bootstrapped());
      assert(state.availability == wfrac_device_model::AvailabilityState::unknown &&
             binding.admit_write(target) == BindingError::invalid_binding && session.attempts == 0U);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(report.validated_raw_size == 0U && transport.calls() == 1U && time.calls == 1U);
    }
    for (int change = 0; change < 7; ++change) {
      assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
      assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
      restore();
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({{{}, accepted}}, &state);
      SchemeCache cache{change == 6 ? SchemeKnowledge::https_confirmed : SchemeKnowledge::http_confirmed};
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::accepted);
      const auto before = binding.identity_generation();
      if (change == 0) {
        assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
      } else if (change == 1) {
        assert(binding.adopt_bootstrap(target, TransportError::timeout, 0, {}, 0) == BindingError::transport);
      } else if (change == 2) {
        assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
      } else if (change == 3) {
        binding.reset();
      } else {
        cache.knowledge = change == 4 ? SchemeKnowledge::unknown :
            change == 5 ? SchemeKnowledge::https_confirmed : SchemeKnowledge::http_confirmed;
      }
      assert((binding.identity_generation() == before) == (change >= 4));
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::state_error);
      assert(transport.calls() == 1U && time.calls == 1U && !session.binding && !state.pending.intent);
      assert(report.validated_raw_size == 0U && !state.observed.has_value);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(report.validated_raw_size == 0U && transport.calls() == 1U && time.calls == 1U);
    }
    {
      assert(binding.initialize(target, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
      assert(binding.adopt_bootstrap(target, TransportError::none, 200, view(bootstrap), bootstrap.size()) == BindingError::none);
      restore();
      wfrac_device_model::DeviceState state{};
      ScriptedTransport transport({{{}, accepted}}, &state);
      SchemeCache cache{SchemeKnowledge::http_confirmed};
      FakeTimeProvider time;
      ProfiledVerificationSession session{};
      ProfiledVerificationReport report{};
      assert(begin_profiled_set_aircon_stat_verification(intent, {raw.data(), raw.size()}, binding,
          &time, endpoint, cache, transport, {1}, buffers, state, session, report) == Outcome::accepted);
      const auto saved = session;
      const auto saved_state = state;
      const auto old_epoch = binding.identity_generation();
      const ClientEndpoint changed{"changed.invalid", 51444, 1000};
      assert(binding.initialize({changed.host, changed.port}, "device", "client",
          {id.data(), id.size()}, {mac.data(), mac.size()}));
      assert(binding.identity_generation() != old_epoch);
      assert(perform_profiled_post_write_readback(binding, &time, changed, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(session.binding == saved.binding && session.generation == saved.generation &&
             session.attempts == saved.attempts && session.state == saved.state && session.cache == saved.cache);
      assert_state_preserved(state, saved_state);
      assert_profiled_session_preserved(session, saved);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::state_error);
      assert(!session.binding && !state.pending.intent && !state.observed.has_value &&
             time.calls == 1U && transport.calls() == 1U);
      assert(report.validated_raw_size == 0U);
      assert(perform_profiled_post_write_readback(binding, &time, endpoint, cache, transport,
          buffers, state, session, report) == Outcome::invalid_argument);
      assert(time.calls == 1U && transport.calls() == 1U && report.validated_raw_size == 0U);
    }
  }
  {
    using namespace wfrac_client;
    std::array<uint8_t, 32> id{}, mac{}, status_id{}, firm{}, wireless{}, mcu{};
    std::array<uint8_t, 128> scratch{};
    std::array<uint8_t, 42> parsed_raw{};
    std::array<uint8_t, 1024> out{};
    BindingScratch work{{status_id.data(), status_id.size()}, {scratch.data(), scratch.size()},
                        {parsed_raw.data(), parsed_raw.size()}, {firm.data(), firm.size()},
                        {wireless.data(), wireless.size()}, {mcu.data(), mcu.size()}};
    ProfiledDeviceBinding binding;
    BindingEndpoint endpoint{"unit.test", 51443};
    FakeTimeProvider time;
    assert(binding.initialize(endpoint, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
    wfrac_api::ApiRequestView request{};
    const auto frame = make_frame(false);
    assert(binding.build_device_info(endpoint, &time, {out.data(), out.size()}, &request) == BindingError::none);
    assert(std::strcmp(request.path, "/beaver/command/getDeviceInfo") == 0);
    assert(std::string(reinterpret_cast<const char*>(request.body.data), request.body.size) ==
           "{\"apiVer\":\"1.0\",\"command\":\"getDeviceInfo\",\"deviceId\":\"device\",\"operatorId\":\"client\",\"timestamp\":1700000000}");
    time.calls = 0U;
    out.fill(0xA5);
    assert(binding.build_set(endpoint, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    assert(time.calls == 0U && request.path == nullptr && out[0] == 0xA5);
    const std::string bootstrap = "{\"command\":\"getDeviceInfo\",\"result\":0,\"contents\":{\"airconId\":\"ac\",\"macAddress\":\"mac\"}}";
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    std::string status = get_response(frame, "ac");
    status.insert(status.size() - 2U, ",\"firmType\":\"WF-RAC\",\"wireless\":{\"firmVer\":\"010\"},\"mcu\":{\"firmVer\":\"142\"}");
    assert(binding.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), work) == BindingError::none);
    assert(binding.profile() == wfrac_api::AccountProfile::v2);
    assert(binding.build_status(endpoint, &time, {out.data(), out.size()}, &request) == BindingError::none);
    assert(std::strcmp(request.path, "/beaver/command/getAirconStat") == 0);
    assert(std::string(reinterpret_cast<const char*>(request.body.data), request.body.size) ==
           "{\"apiVer\":\"1.0\",\"command\":\"getAirconStat\",\"deviceId\":\"device\",\"operatorId\":\"client\",\"timestamp\":1700000000,\"contents\":{\"airconId\":\"ac\"}}");
    assert(binding.build_set(endpoint, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    const std::string json(reinterpret_cast<const char*>(request.body.data), request.body.size);
    assert(std::strcmp(request.path, "/beaver/command/setAirconStat") == 0);
    assert(json == "{\"apiVer\":\"2.0\",\"command\":\"setAirconStat\",\"deviceId\":\"device\",\"operatorId\":\"mac\",\"timestamp\":1700000000,\"opemode\":0,\"contents\":{\"airconId\":\"ac\",\"airconStat\":\"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAIAi+aAAAAAAAAAAAAAAAAAP46\"}}");
    assert(json.find("\"operatorId\":\"mac\"") != std::string::npos);
    assert(json.find("\"opemode\":0") != std::string::npos);
    assert(binding.adopt_status(endpoint, wfrac_transport::TransportError::timeout, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), work) == BindingError::transport);
    const auto calls = time.calls; out.fill(0xA5);
    assert(binding.build_set(endpoint, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    assert(time.calls == calls && request.path == nullptr && out[0] == 0xA5);
    assert(binding.build_status({"unit.test", 1}, &time, {out.data(), out.size()}, &request) == BindingError::endpoint_mismatch);
    auto adopt = [&](const std::string& body) {
      return binding.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
          {reinterpret_cast<const uint8_t*>(body.data()), body.size()}, body.size(), work);
    };
    auto restore_profile = [&] {
      assert(adopt(status) == BindingError::none);
      assert(binding.profile() == wfrac_api::AccountProfile::v2);
    };
    auto blocked = [&] {
      out.fill(0xA5);
      request = {"stale", {out.data(), 1}, 1, wfrac_api::TimeQuality::trusted};
      const auto prior = time.calls;
      assert(binding.build_set(endpoint, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
      assert(time.calls == prior && request.path == nullptr && request.body.data == nullptr &&
             request.body.size == 0U && request.timestamp == 0 &&
             request.time_quality == wfrac_api::TimeQuality::unavailable);
      for (auto byte : out) assert(byte == 0xA5);
    };
    auto bootstrap_failure = [&](BindingEndpoint ep, wfrac_transport::TransportError transport, int http,
                                 const std::string& body, std::size_t capacity, BindingError expected) {
      assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
          {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
      restore_profile();
      assert(binding.adopt_bootstrap(ep, transport, http,
          {reinterpret_cast<const uint8_t*>(body.data()), body.size()}, capacity) == expected);
      assert(!binding.bootstrapped() && binding.profile() == wfrac_api::AccountProfile::unknown);
      assert(id[0] == 0 && mac[0] == 0);
      blocked();
      assert(binding.build_status(endpoint, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    };
    bootstrap_failure({"other", 51443}, wfrac_transport::TransportError::none, 200, bootstrap, bootstrap.size(), BindingError::endpoint_mismatch);
    bootstrap_failure({"unit.test", 1}, wfrac_transport::TransportError::none, 200, bootstrap, bootstrap.size(), BindingError::endpoint_mismatch);
    bootstrap_failure(endpoint, wfrac_transport::TransportError::timeout, 200, bootstrap, bootstrap.size(), BindingError::transport);
    bootstrap_failure(endpoint, wfrac_transport::TransportError::none, 503, bootstrap, bootstrap.size(), BindingError::http);
    for (const char* bad : {
        "{\"command\":\"wrong\",\"result\":0,\"contents\":{}}",
        "{\"result\":0,\"contents\":{}}",
        "{\"command\":\"getDeviceInfo\",\"contents\":{}}",
        "{\"command\":\"getDeviceInfo\",\"result\":0}",
        "{"}) {
      const std::string body = bad;
      bootstrap_failure(endpoint, wfrac_transport::TransportError::none, 200, body, body.size(), BindingError::envelope);
    }
    const std::string denied = "{\"command\":\"getDeviceInfo\",\"result\":1,\"contents\":{\"airconId\":\"ac\"}}";
    bootstrap_failure(endpoint, wfrac_transport::TransportError::none, 200, denied, denied.size(), BindingError::result);
    for (const char* contents : {"{}", "{\"airconId\":\"\"}", "{\"airconId\":null}",
                                 "{\"airconId\":\"ac\",\"airconId\":\"ac\"}",
                                 "{\"airconId\":\"ac\",\"macAddress\":null}",
                                 "{\"airconId\":\"ac\",\"macAddress\":\"\"}",
                                 "{\"airconId\":\"ac\",\"macAddress\":\"m\",\"macAddress\":\"m\"}"}) {
      const std::string body = std::string("{\"command\":\"getDeviceInfo\",\"result\":0,\"contents\":") + contents + "}";
      bootstrap_failure(endpoint, wfrac_transport::TransportError::none, 200, body, body.size(), BindingError::parser);
    }
    bootstrap_failure(endpoint, wfrac_transport::TransportError::none, 200, bootstrap, bootstrap.size()-1U, BindingError::capacity);
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    restore_profile();
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    assert(binding.bootstrapped() && binding.profile() == wfrac_api::AccountProfile::unknown); blocked();
    restore_profile();
    assert(binding.adopt_status({"unit.test", 1}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), work) == BindingError::endpoint_mismatch);
    blocked();
    restore_profile();
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200, {nullptr, 1U}, 1U) == BindingError::capacity);
    assert(!binding.bootstrapped() && id[0] == 0 && mac[0] == 0); blocked();
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    restore_profile();
    assert(binding.adopt_status(endpoint, wfrac_transport::TransportError::none, 503,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), work) == BindingError::http);
    blocked();
    restore_profile();
    auto nonzero = status; nonzero.replace(nonzero.find("\"result\":0"), 10U, "\"result\":1");
    assert(adopt(nonzero) == BindingError::result); blocked();
    restore_profile();
    assert(binding.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size() - 1U, work) == BindingError::capacity);
    blocked();
    restore_profile();
    assert(adopt("{") == BindingError::envelope); blocked();
    restore_profile();
    assert(adopt("{\"command\":\"wrong\",\"result\":0,\"contents\":{}}") == BindingError::envelope); blocked();
    restore_profile();
    assert(adopt("{\"command\":\"getAirconStat\",\"result\":0}") == BindingError::envelope); blocked();
    restore_profile();
    assert(adopt("{\"command\":\"getAirconStat\",\"contents\":{}}") == BindingError::envelope); blocked();
    restore_profile();
    assert(adopt("{\"result\":0,\"contents\":{}}") == BindingError::envelope); blocked();
    restore_profile();
    assert(adopt(get_response(frame)) == BindingError::identity); blocked();
    for (const char* mismatch : {"a", "acx"}) {
      restore_profile();
      assert(adopt(get_response(frame, mismatch)) == BindingError::identity);
      assert(!binding.bootstrapped()); blocked();
      assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
          {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    }
    for (const char* meta : {",\"firmType\":null", ",\"mcu\":{\"firmVer\":true}",
                             ",\"wireless\":{},\"wireless\":{}"}) {
      restore_profile();
      auto invalid_status = get_response(frame, "ac");
      invalid_status.insert(invalid_status.size() - 2U, meta);
      assert(adopt(invalid_status) == BindingError::parser); blocked();
    }
    for (int which = 0; which < 6; ++which) {
      restore_profile();
      auto limited = work;
      switch (which) {
        case 0: limited.status_id.size = 2U; break;
        case 1: limited.base64.size = 56U; break;
        case 2: limited.raw.size = 41U; break;
        case 3: limited.firm.size = 6U; break;
        case 4: limited.wireless.size = 3U; break;
        case 5: limited.mcu.size = 3U; break;
      }
      assert(binding.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
          {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), limited) == BindingError::capacity);
      blocked();
    }
    restore_profile();
    auto exact = work;
    exact.status_id.size = 3U; exact.base64.size = 57U; exact.raw.size = 42U;
    exact.firm.size = 7U; exact.wireless.size = 4U; exact.mcu.size = 4U;
    assert(binding.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), exact) == BindingError::none);
    restore_profile();
    auto broken = frame; broken[19] ^= 1U;
    assert(adopt(get_response(broken, "ac")) == BindingError::parser); blocked();
    restore_profile();
    broken = frame; broken[40] ^= 1U;
    assert(adopt(get_response(broken, "ac")) == BindingError::parser); blocked();
    restore_profile();
    auto short_work = work; short_work.raw.size = 1U;
    assert(binding.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), short_work) == BindingError::capacity);
    blocked();
    restore_profile();
    assert(adopt(get_response(frame, "other")) == BindingError::identity);
    assert(!binding.bootstrapped()); blocked();
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    restore_profile();
    restore_profile();
    assert(adopt("{\"command\":\"getAirconStat\",\"result\":0,\"contents\":{\"airconId\":\"ac\",\"airconStat\":\"AA=A\"}}") == BindingError::parser);
    blocked();
    restore_profile();
    assert(binding.adopt_status({"other-host", 51443}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), work) == BindingError::endpoint_mismatch);
    blocked();
    restore_profile();
    const std::string unknown_status = get_response(frame, "ac");
    assert(adopt(unknown_status) == BindingError::none);
    assert(binding.profile() == wfrac_api::AccountProfile::unknown); blocked();
    restore_profile();
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::timeout, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::transport);
    assert(!binding.bootstrapped() && id[0] == 0 && mac[0] == 0); blocked();
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    restore_profile();
    std::array<uint8_t, 32> id2{}, mac2{};
    ProfiledDeviceBinding second;
    assert(second.initialize({"other.test", 51443}, "device2", "client2", {id2.data(), id2.size()}, {mac2.data(), mac2.size()}));
    const std::string bootstrap2 = "{\"command\":\"getDeviceInfo\",\"result\":0,\"contents\":{\"airconId\":\"ac2\"}}";
    assert(second.adopt_bootstrap({"other.test", 51443}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap2.data()), bootstrap2.size()}, bootstrap2.size()) == BindingError::none);
    std::array<uint8_t, 2> short_id{};
    std::array<uint8_t, 2> short_mac{};
    ProfiledDeviceBinding tiny;
    assert(tiny.initialize(endpoint, "d", "c", {short_id.data(), short_id.size()}, {short_mac.data(), short_mac.size()}));
    const std::string tiny_bootstrap = "{\"command\":\"getDeviceInfo\",\"result\":0,\"contents\":{\"airconId\":\"a\",\"macAddress\":\"m\"}}";
    auto tiny_status = get_response(frame, "a");
    tiny_status.insert(tiny_status.size() - 2U, ",\"firmType\":\"WF-RAC\",\"mcu\":{\"firmVer\":\"142\"}");
    assert(tiny.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(tiny_bootstrap.data()), tiny_bootstrap.size()}, tiny_bootstrap.size()) == BindingError::none);
    assert(tiny.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(tiny_status.data()), tiny_status.size()}, tiny_status.size(), work) == BindingError::none);
    assert(tiny.profile() == wfrac_api::AccountProfile::v2);
    assert(tiny.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::capacity);
    assert(!tiny.bootstrapped() && short_id[0] == 0 && short_mac[0] == 0);
    out.fill(0xA5); request = {"stale", {out.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    const auto tiny_calls = time.calls;
    assert(tiny.build_set(endpoint, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    assert(time.calls == tiny_calls && request.path == nullptr && request.body.data == nullptr &&
           request.body.size == 0U && request.timestamp == 0 && request.time_quality == wfrac_api::TimeQuality::unavailable);
    for (auto byte : out) assert(byte == 0xA5);
    std::array<uint8_t, 16> enough_id{};
    assert(tiny.initialize(endpoint, "d", "c", {enough_id.data(), enough_id.size()}, {short_mac.data(), short_mac.size()}));
    assert(tiny.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(tiny_bootstrap.data()), tiny_bootstrap.size()}, tiny_bootstrap.size()) == BindingError::none);
    assert(tiny.adopt_status(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(tiny_status.data()), tiny_status.size()}, tiny_status.size(), work) == BindingError::none);
    assert(tiny.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::capacity);
    assert(!tiny.bootstrapped() && tiny.profile() == wfrac_api::AccountProfile::unknown && enough_id[0] == 0 && short_mac[0] == 0);
    assert(tiny.build_status(endpoint, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    out.fill(0xA5); request = {"stale", {out.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    const auto mac_failure_calls = time.calls;
    assert(tiny.build_set(endpoint, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    assert(time.calls == mac_failure_calls && request.path == nullptr && request.body.data == nullptr &&
           request.body.size == 0U && request.timestamp == 0 && request.time_quality == wfrac_api::TimeQuality::unavailable);
    for (auto byte : out) assert(byte == 0xA5);
    assert(!tiny.initialize(endpoint, "", "c", {enough_id.data(), enough_id.size()}, {short_mac.data(), short_mac.size()}));
    assert(!tiny.bootstrapped());
    auto status2 = get_response(frame, "ac2");
    status2.insert(status2.size() - 2U, ",\"firmType\":\"WF-RAC\",\"mcu\":{\"firmVer\":\"131\"}");
    assert(second.adopt_status({"other.test", 51443}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status2.data()), status2.size()}, status2.size(), work) == BindingError::none);
    assert(second.profile() == wfrac_api::AccountProfile::v1);
    assert(second.build_status({"other.test", 51443}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    assert(std::strcmp(request.path, "/beaver/command/getAirconStat") == 0);
    assert(std::string(reinterpret_cast<const char*>(request.body.data), request.body.size) ==
           "{\"apiVer\":\"1.0\",\"command\":\"getAirconStat\",\"deviceId\":\"device2\",\"operatorId\":\"client2\",\"timestamp\":1700000000,\"contents\":{\"airconId\":\"ac2\"}}");
    assert(second.build_set({"other.test", 51443}, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    const std::string second_json(reinterpret_cast<const char*>(request.body.data), request.body.size);
    assert(std::strcmp(request.path, "/beaver/command/setAirconStat") == 0);
    assert(second_json == "{\"apiVer\":\"1.0\",\"command\":\"setAirconStat\",\"deviceId\":\"device2\",\"operatorId\":\"client2\",\"timestamp\":1700000000,\"contents\":{\"airconId\":\"ac2\",\"airconStat\":\"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAIAi+aAAAAAAAAAAAAAAAAAP46\"}}");
    assert(second_json.find("\"operatorId\":\"client2\"") != std::string::npos);
    assert(second_json.find("\"deviceId\":\"device2\"") != std::string::npos);
    assert(second_json.find("\"opemode\"") == std::string::npos);
    assert(binding.initialize(endpoint, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
    assert(!binding.bootstrapped() && binding.profile() == wfrac_api::AccountProfile::unknown);
    assert(binding.build_status(endpoint, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    blocked();
    assert(second.bootstrapped() && second.profile() == wfrac_api::AccountProfile::v1);
    assert(second.build_set({"other.test", 51443}, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    assert(std::strcmp(request.path, "/beaver/command/setAirconStat") == 0);
    assert(std::string(reinterpret_cast<const char*>(request.body.data), request.body.size) == second_json);
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    blocked();
    restore_profile();
    assert(binding.initialize({"new.test", 51444}, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
    assert(!binding.bootstrapped() && binding.profile() == wfrac_api::AccountProfile::unknown);
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::endpoint_mismatch);
    assert(binding.build_status({"new.test", 51444}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    out.fill(0xA5); request = {"stale", {out.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    const auto reinit_calls = time.calls;
    assert(binding.build_set({"new.test", 51444}, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    assert(time.calls == reinit_calls && request.path == nullptr && request.body.data == nullptr &&
           request.body.size == 0U && request.timestamp == 0 && request.time_quality == wfrac_api::TimeQuality::unavailable);
    for (auto byte : out) assert(byte == 0xA5);
    assert(binding.adopt_bootstrap({"new.test", 51444}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    assert(binding.build_set({"new.test", 51444}, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    assert(binding.adopt_status({"new.test", 51444}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), work) == BindingError::none);
    assert(binding.build_set({"new.test", 51444}, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    assert(std::string(reinterpret_cast<const char*>(request.body.data), request.body.size) == json);
    assert(second.bootstrapped() && second.profile() == wfrac_api::AccountProfile::v1);
    assert(second.build_set({"other.test", 51443}, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    assert(std::strcmp(request.path, "/beaver/command/setAirconStat") == 0);
    assert(std::string(reinterpret_cast<const char*>(request.body.data), request.body.size) == second_json);
    assert(binding.initialize(endpoint, "device", "client", {id.data(), id.size()}, {mac.data(), mac.size()}));
    assert(binding.adopt_bootstrap(endpoint, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap.data()), bootstrap.size()}, bootstrap.size()) == BindingError::none);
    restore_profile();
    assert(binding.bootstrapped() && binding.profile() == wfrac_api::AccountProfile::v2);
    assert(binding.build_set(endpoint, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    const std::string first_again(reinterpret_cast<const char*>(request.body.data), request.body.size);
    assert(first_again == json);
    assert(second.adopt_status({"other.test", 51443}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status.data()), status.size()}, status.size(), work) == BindingError::identity);
    assert(!second.bootstrapped());
    assert(second.adopt_bootstrap({"other.test", 51443}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(bootstrap2.data()), bootstrap2.size()}, bootstrap2.size()) == BindingError::none);
    auto status2v2 = status2;
    status2v2.replace(status2v2.find("131"), 3U, "142");
    assert(second.adopt_status({"other.test", 51443}, wfrac_transport::TransportError::none, 200,
        {reinterpret_cast<const uint8_t*>(status2v2.data()), status2v2.size()}, status2v2.size(), work) == BindingError::none);
    assert(second.profile() == wfrac_api::AccountProfile::v2);
    out.fill(0xA5); const auto before_missing_mac = time.calls;
    request = {"stale", {out.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    assert(second.build_set({"other.test", 51443}, {frame.data(), frame.size()}, &time, {out.data(), out.size()}, &request) == BindingError::invalid_binding);
    assert(time.calls == before_missing_mac && request.path == nullptr && request.body.data == nullptr &&
           request.body.size == 0U && request.timestamp == 0 && request.time_quality == wfrac_api::TimeQuality::unavailable);
    for (auto byte : out) assert(byte == 0xA5);
    out.fill(0xA5); request = {"stale", {out.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    assert(second.build_set({"different.test", 51443}, {frame.data(), frame.size()}, &time,
                            {out.data(), out.size()}, &request) == BindingError::endpoint_mismatch);
    assert(time.calls == before_missing_mac && request.path == nullptr && request.body.data == nullptr &&
           request.body.size == 0U && request.timestamp == 0 && request.time_quality == wfrac_api::TimeQuality::unavailable);
    for (auto byte : out) assert(byte == 0xA5);
    assert(second.build_status({"other.test", 51443}, &time, {out.data(), out.size()}, &request) == BindingError::none);
    const std::string read_json(reinterpret_cast<const char*>(request.body.data), request.body.size);
    assert(read_json.find("\"apiVer\":\"1.0\"") != std::string::npos);
    assert(read_json.find("\"operatorId\":\"client2\"") != std::string::npos);
    assert(second.build_device_info({"different.test", 51443}, &time, {out.data(), out.size()}, &request) == BindingError::endpoint_mismatch);
    assert(second.adopt_bootstrap({"other.test", 51443}, wfrac_transport::TransportError::none, 403,
        {reinterpret_cast<const uint8_t*>(bootstrap2.data()), bootstrap2.size()}, bootstrap2.size()) == BindingError::http);
    assert(!second.bootstrapped() && id2[0] == 0 && mac2[0] == 0);
    binding.reset();
    assert(!binding.bootstrapped());
  }
  using wfrac_client::ControlVerificationOutcome;
  const auto on_frame = make_frame(true);
  const auto off_frame = make_frame(false);
  const std::string read_on = get_response(on_frame);
  const std::string read_off = get_response(off_frame);
  constexpr char kWriteAccepted[] = "{\"command\":\"setAirconStat\",\"result\":0}";
  constexpr char kWriteRejected[] = "{\"command\":\"setAirconStat\",\"result\":2}";

  {  // Accepted is not confirmed until an authoritative matching readback arrives.
    wfrac_device_model::DeviceState state{};
    ScriptedTransport transport({{{}, kWriteAccepted}, {{}, read_on.c_str()}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{3U, 9U, true, true};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 1U) ==
           ControlVerificationOutcome::accepted);
    assert(state.pending.phase == wfrac_device_model::PendingCommandPhase::verifying &&
           state.desired.power == wfrac_device_model::PowerState::on);
    assert(session.write_accepted && session.readback_attempts == 0U &&
           session.max_readback_attempts == 1U && !session.conflicting_observation_seen);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) == ControlVerificationOutcome::confirmed);
    assert(state.observed.has_value && state.observed.value.power == wfrac_device_model::PowerState::on &&
           !state.pending.intent.has_value() && !state.desired.power.has_value() && transport.calls() == 2U);
  }

  {  // Busy rejection preserves the accepted command for either normal terminal readback.
    const std::array<wfrac_device_model::CommandIntent, 2> duplicates{{
        wfrac_device_model::SetPowerIntent{wfrac_device_model::PowerState::on},
        wfrac_device_model::SetModeIntent{wfrac_device_model::HvacMode::heat}}};
    for (bool converges : {false, true}) {
      wfrac_device_model::DeviceState state{};
      state.observed.has_value = true;
      state.observed.value.power = wfrac_device_model::PowerState::off;
      state.desired.mode = wfrac_device_model::HvacMode::dry;
      state.desired.fan = wfrac_device_model::FanSetting::speed2;
      state.desired.target_temperature_centi_celsius = 2100;
      state.availability = wfrac_device_model::AvailabilityState::available;
      ScriptedTransport transport({{{}, kWriteAccepted}, {{}, converges ? read_on.c_str() : read_off.c_str()}}, &state);
      FakeTimeProvider time{};
      Fixture fixture{};
      wfrac_client::PostWriteVerificationSession session{};
      wfrac_client::ControlVerificationReport report{};
      assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 1U) ==
             ControlVerificationOutcome::accepted);
      const auto saved_session = session;
      const auto saved_state = state;
      const auto saved_time_calls = time.calls;
      for (const auto& intent : duplicates) {
        assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 3U, intent) ==
               ControlVerificationOutcome::state_error);
        assert(report.outcome == ControlVerificationOutcome::state_error && transport.calls() == 1U &&
               time.calls == saved_time_calls);
        assert_session_preserved(session, saved_session);
        assert_state_preserved(state, saved_state);
      }
      assert(readback(&time, &transport, &state, &session, &report, &fixture) ==
             (converges ? ControlVerificationOutcome::confirmed : ControlVerificationOutcome::not_confirmed));
      assert(transport.calls() == 2U && !state.pending.intent.has_value() && !session.write_accepted &&
             session.readback_attempts == 1U && state.observed.has_value &&
             state.observed.value.power == (converges ? wfrac_device_model::PowerState::on :
                                                        wfrac_device_model::PowerState::off));
    }
  }

  {  // Preserve consumed readback budget, conflict history, and a newer desired target.
    wfrac_device_model::DeviceState state{};
    ScriptedTransport transport({{{}, kWriteAccepted}, {{}, read_off.c_str()}, {{}, read_on.c_str()}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 2U) ==
           ControlVerificationOutcome::accepted);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) == ControlVerificationOutcome::verifying);
    assert(wfrac_device_model::stage_desired_intent(
               wfrac_device_model::SetPowerIntent{wfrac_device_model::PowerState::off}, &state) ==
           wfrac_device_model::DeviceStateError::none);
    const auto saved_session = session;
    const auto saved_state = state;
    const auto saved_time_calls = time.calls;
    assert(begin(off_frame, &time, &transport, &state, &session, &report, &fixture, 9U,
                 wfrac_device_model::SetPowerIntent{wfrac_device_model::PowerState::off}) ==
           ControlVerificationOutcome::state_error);
    assert_session_preserved(session, saved_session);
    assert_state_preserved(state, saved_state);
    assert(transport.calls() == 2U && time.calls == saved_time_calls);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) == ControlVerificationOutcome::confirmed);
    assert(transport.calls() == 3U && session.readback_attempts == 2U && session.conflicting_observation_seen &&
           !state.pending.intent.has_value() && state.desired.power == wfrac_device_model::PowerState::off);
  }

  {  // Invalid input/intent neither dispatches a write nor erases caller session state.
    wfrac_device_model::DeviceState state{};
    ScriptedTransport transport({}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{3U, 9U, true, true};
    const auto saved_session = session;
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, nullptr, &transport, &state, &session, &report, &fixture, 1U) ==
           ControlVerificationOutcome::invalid_argument);
    assert(begin(on_frame, &time, &transport, nullptr, &session, &report, &fixture, 1U) ==
           ControlVerificationOutcome::invalid_argument);
    assert(begin(on_frame, &time, &transport, &state, nullptr, &report, &fixture, 1U) ==
           ControlVerificationOutcome::invalid_argument);
    assert(begin(on_frame, &time, &transport, &state, &session, nullptr, &fixture, 1U) ==
           ControlVerificationOutcome::invalid_argument);
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 0U) ==
           ControlVerificationOutcome::invalid_argument);
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 1U,
                 wfrac_device_model::SetPowerIntent{wfrac_device_model::PowerState::unknown}) ==
           ControlVerificationOutcome::state_error);
    assert_session_preserved(session, saved_session);
    assert(transport.calls() == 0U && time.calls == 0U && !state.pending.intent.has_value() &&
           !state.desired.power.has_value() && !state.observed.has_value);
  }

  {  // A mismatching authoritative observation is retained and never overwritten by desired state.
    wfrac_device_model::DeviceState state{};
    ScriptedTransport transport({{{}, kWriteAccepted}, {{}, read_off.c_str()}, {{}, read_on.c_str()}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 1U) ==
           ControlVerificationOutcome::accepted);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) ==
           ControlVerificationOutcome::not_confirmed);
    assert(session.conflicting_observation_seen && state.observed.has_value &&
           state.observed.value.power == wfrac_device_model::PowerState::off &&
           state.desired.power == wfrac_device_model::PowerState::on && !state.pending.intent.has_value() &&
           transport.calls() == 2U);
  }

  {  // A bounded second caller-scheduled readback may observe eventual convergence.
    wfrac_device_model::DeviceState state{};
    ScriptedTransport transport({{{}, kWriteAccepted}, {{}, read_off.c_str()}, {{}, read_on.c_str()}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 2U) ==
           ControlVerificationOutcome::accepted);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) == ControlVerificationOutcome::verifying);
    assert(state.pending.intent.has_value() && state.observed.value.power == wfrac_device_model::PowerState::off);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) == ControlVerificationOutcome::confirmed);
    assert(!state.pending.intent.has_value() && transport.calls() == 3U);
  }

  {  // Readback timeout is terminal and does not retry the write.
    wfrac_device_model::DeviceState state{};
    ScriptedTransport transport({{{}, kWriteAccepted}, {wfrac_transport::TransportError::timeout, nullptr}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 2U) ==
           ControlVerificationOutcome::accepted);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) ==
           ControlVerificationOutcome::readback_transport_failure);
    assert(report.transport_error == wfrac_transport::TransportError::timeout && !state.pending.intent.has_value() &&
           state.desired.power == wfrac_device_model::PowerState::on && transport.calls() == 2U);
  }

  {  // Present matching identity and absent identity both preserve compatibility.
    const std::array<const char*, 2> identities{{"synthetic-aircon", nullptr}};
    for (const char* id : identities) {
      wfrac_device_model::DeviceState state{};
      const std::string matching_response = get_response(on_frame, id);
      ScriptedTransport transport({{{}, kWriteAccepted}, {{}, matching_response.c_str()}}, &state);
      FakeTimeProvider time{};
      Fixture fixture{};
      wfrac_client::PostWriteVerificationSession session{};
      wfrac_client::ControlVerificationReport report{};
      assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 1U) ==
             ControlVerificationOutcome::accepted);
      assert(readback(&time, &transport, &state, &session, &report, &fixture) ==
             ControlVerificationOutcome::confirmed);
      assert(state.observed.value.power == wfrac_device_model::PowerState::on && transport.calls() == 2U);
    }
  }

  {  // Mismatching identity fails closed without reconciling the other device's frame.
    wfrac_device_model::DeviceState state{};
    const std::string mismatch_response = get_response(on_frame, "other-aircon");
    ScriptedTransport transport({{{}, kWriteAccepted}, {{}, mismatch_response.c_str()}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 2U) ==
           ControlVerificationOutcome::accepted);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) ==
           ControlVerificationOutcome::readback_identity_mismatch);
    assert(!state.observed.has_value && !state.pending.intent.has_value() && !session.write_accepted &&
           transport.calls() == 2U);
  }

  {  // Malformed escaped identity fails before touching the observed snapshot.
    wfrac_device_model::DeviceState state{};
    std::string malformed_response = get_response(on_frame);
    const std::string contents = "\"contents\":{";
    malformed_response.replace(malformed_response.find(contents), contents.size(),
                               "\"contents\":{\"airconId\":\"\\uD800\",");
    ScriptedTransport transport({{{}, kWriteAccepted}, {{}, malformed_response.c_str()}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    wfrac_client::PostWriteVerificationSession session{};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 2U) ==
           ControlVerificationOutcome::accepted);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) ==
           ControlVerificationOutcome::readback_response_failure);
    assert(report.response_error != wfrac_api::ApiResponseError::none && !state.observed.has_value &&
           !state.pending.intent.has_value() && !session.write_accepted && transport.calls() == 2U);
  }

  {  // An identity too large for the caller's bounded request buffer is rejected, never truncated.
    wfrac_device_model::DeviceState state{};
    const std::string oversized_id(280U, 'x');
    const std::string oversized_response = get_response(on_frame, oversized_id.c_str());
    ScriptedTransport transport({{{}, kWriteAccepted}, {{}, oversized_response.c_str()}}, &state);
    FakeTimeProvider time{};
    Fixture fixture{};
    fixture.buffers.request_buffer = {fixture.short_request.data(), fixture.short_request.size()};
    wfrac_client::PostWriteVerificationSession session{};
    wfrac_client::ControlVerificationReport report{};
    assert(begin(on_frame, &time, &transport, &state, &session, &report, &fixture, 2U) ==
           ControlVerificationOutcome::accepted);
    assert(readback(&time, &transport, &state, &session, &report, &fixture) ==
           ControlVerificationOutcome::readback_response_failure);
    assert(report.response_error == wfrac_api::ApiResponseError::output_too_small &&
           !state.observed.has_value && !state.pending.intent.has_value() && !session.write_accepted &&
           transport.calls() == 2U);
  }

  {  // Write transport and application failures never enter verification.
    wfrac_device_model::DeviceState transport_state{};
    ScriptedTransport transport_failure({{wfrac_transport::TransportError::connection_failure, nullptr}}, &transport_state);
    FakeTimeProvider transport_time{};
    Fixture transport_fixture{};
    wfrac_client::PostWriteVerificationSession transport_session{3U, 9U, true, true};
    wfrac_client::ControlVerificationReport transport_report{};
    assert(begin(on_frame, &transport_time, &transport_failure, &transport_state, &transport_session, &transport_report,
                 &transport_fixture, 1U) == ControlVerificationOutcome::write_transport_failure);
    assert(!transport_state.pending.intent.has_value() && transport_failure.calls() == 1U);
    assert(!transport_session.write_accepted && transport_session.readback_attempts == 0U &&
           transport_session.max_readback_attempts == 0U && !transport_session.conflicting_observation_seen);

    wfrac_device_model::DeviceState rejected_state{};
    ScriptedTransport rejected({{{}, kWriteRejected}}, &rejected_state);
    FakeTimeProvider rejected_time{};
    Fixture rejected_fixture{};
    wfrac_client::PostWriteVerificationSession rejected_session{3U, 9U, true, true};
    wfrac_client::ControlVerificationReport rejected_report{};
    assert(begin(on_frame, &rejected_time, &rejected, &rejected_state, &rejected_session, &rejected_report,
                 &rejected_fixture, 1U) == ControlVerificationOutcome::write_rejected);
    assert(rejected_report.application_result == 2 && !rejected_state.pending.intent.has_value() && rejected.calls() == 1U);
    assert(!rejected_session.write_accepted && rejected_session.readback_attempts == 0U &&
           rejected_session.max_readback_attempts == 0U && !rejected_session.conflicting_observation_seen);
  }

  return 0;
}
