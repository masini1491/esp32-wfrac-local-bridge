#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "wfrac_api/api_request.hpp"
#include "wfrac_api/firmware_profile.hpp"
#include "wfrac_protocol/base64.hpp"
#include "wfrac_protocol/crc16.hpp"

namespace {

class FakeTimeProvider final : public wfrac_api::ITimeProvider {
 public:
  wfrac_api::TimeSample now() override {
    ++calls;
    return sample;
  }

  wfrac_api::TimeSample sample{};
  std::size_t calls = 0;
};

constexpr wfrac_api::ApiClientContext kContext{"1.0", "device", "operator"};

std::string body_text(const wfrac_api::ApiRequestView& request) {
  return {reinterpret_cast<const char*>(request.body.data), request.body.size};
}

std::array<uint8_t, 42> valid_aircon_stat() {
  std::array<uint8_t, 42> raw{};
  const uint16_t command_crc = wfrac_protocol::crc16_ccitt(raw.data(), 19U);
  raw[19] = static_cast<uint8_t>(command_crc & 0xFFU);
  raw[20] = static_cast<uint8_t>(command_crc >> 8U);
  const uint16_t receive_crc = wfrac_protocol::crc16_ccitt(raw.data() + 21U, 19U);
  raw[40] = static_cast<uint8_t>(receive_crc & 0xFFU);
  raw[41] = static_cast<uint8_t>(receive_crc >> 8U);
  return raw;
}

void assert_reset(const wfrac_api::ApiRequestView& request) {
  assert(request.path == nullptr && request.body.data == nullptr && request.body.size == 0U && request.timestamp == 0 &&
         request.time_quality == wfrac_api::TimeQuality::unavailable);
}

std::string aircon_stat_base64(const std::string& json) {
  const std::string marker = "\"airconStat\":\"";
  const std::size_t begin = json.find(marker);
  assert(begin != std::string::npos);
  const std::size_t value_begin = begin + marker.size();
  const std::size_t value_end = json.find('"', value_begin);
  assert(value_end != std::string::npos);
  return json.substr(value_begin, value_end - value_begin);
}

}  // namespace

int main() {
  {
    using namespace wfrac_api;
    FakeTimeProvider time;
    time.sample = {123, TimeQuality::trusted};
    std::array<uint8_t, 1024> output{};
    ApiRequestView request{};
    const auto raw = valid_aircon_stat();
    ProfiledApiContext v1{AccountProfile::v1, "device-one", "client-one", nullptr};
    ProfiledApiContext v2{AccountProfile::v2, "device-two", "client-two", "mac-two"};
    ProfiledApiContext unknown{AccountProfile::unknown, "device-three", "client-three", nullptr};
    auto device = [&](const ProfiledApiContext& c) {
      assert(build_profiled_get_device_info_request(c, &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
      return body_text(request);
    };
    auto read = [&](const ProfiledApiContext& c, const char* id) {
      assert(build_profiled_get_aircon_stat_request(c, id, &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
      return body_text(request);
    };
    const std::string v1_device = "{\"apiVer\":\"1.0\",\"command\":\"getDeviceInfo\",\"deviceId\":\"device-one\",\"operatorId\":\"client-one\",\"timestamp\":123}";
    const std::string v1_read = "{\"apiVer\":\"1.0\",\"command\":\"getAirconStat\",\"deviceId\":\"device-one\",\"operatorId\":\"client-one\",\"timestamp\":123,\"contents\":{\"airconId\":\"aircon-one\"}}";
    assert(device(v1) == v1_device);
    assert(read(v1, "aircon-one") == v1_read);
    assert(device(unknown) == "{\"apiVer\":\"1.0\",\"command\":\"getDeviceInfo\",\"deviceId\":\"device-three\",\"operatorId\":\"client-three\",\"timestamp\":123}");
    assert(read(unknown, "aircon-three") == "{\"apiVer\":\"1.0\",\"command\":\"getAirconStat\",\"deviceId\":\"device-three\",\"operatorId\":\"client-three\",\"timestamp\":123,\"contents\":{\"airconId\":\"aircon-three\"}}");
    auto v2_read_without_mac = v2;
    v2_read_without_mac.module_mac_address = nullptr;
    assert(device(v2_read_without_mac) == "{\"apiVer\":\"1.0\",\"command\":\"getDeviceInfo\",\"deviceId\":\"device-two\",\"operatorId\":\"client-two\",\"timestamp\":123}");
    assert(read(v2_read_without_mac, "aircon-two") == "{\"apiVer\":\"1.0\",\"command\":\"getAirconStat\",\"deviceId\":\"device-two\",\"operatorId\":\"client-two\",\"timestamp\":123,\"contents\":{\"airconId\":\"aircon-two\"}}");
    assert(build_profiled_update_account_info_request(v1, "aircon-one", "UTC", &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
    const std::string v1_write = "{\"apiVer\":\"1.0\",\"command\":\"updateAccountInfo\",\"deviceId\":\"device-one\",\"operatorId\":\"client-one\",\"timestamp\":123,\"contents\":{\"accountId\":\"client-one\",\"airconId\":\"aircon-one\",\"remote\":0,\"timezone\":\"UTC\"}}";
    assert(body_text(request) == v1_write);
    assert(build_profiled_delete_account_info_request(v2, "aircon-two", &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"2.0\",\"command\":\"deleteAccountInfo\",\"deviceId\":\"device-two\",\"operatorId\":\"mac-two\",\"timestamp\":123,\"contents\":{\"accountId\":\"mac-two\",\"airconId\":\"aircon-two\"}}");
    assert(build_profiled_update_account_info_request(v1, "aircon-one", "UTC", &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == v1_write);
    assert(device(v1) == v1_device);
    assert(read(v1, "aircon-one") == v1_read);

    auto rejected = [&](ProfiledApiContext context, int kind) {
      output.fill(0xA5);
      request = {"stale", {output.data(), 1U}, 1, TimeQuality::trusted};
      const auto calls = time.calls;
      ApiRequestError error = ApiRequestError::none;
      switch (kind) {
        case 0: error = build_profiled_get_device_info_request(context, &time, {output.data(), output.size()}, &request); break;
        case 1: error = build_profiled_get_aircon_stat_request(context, "aircon-one", &time, {output.data(), output.size()}, &request); break;
        case 2: error = build_profiled_set_aircon_stat_request(context, "aircon-one", {raw.data(), raw.size()}, &time, {output.data(), output.size()}, &request); break;
        case 3: error = build_profiled_update_account_info_request(context, "aircon-one", "UTC", &time, {output.data(), output.size()}, &request); break;
        case 4: error = build_profiled_delete_account_info_request(context, "aircon-one", &time, {output.data(), output.size()}, &request); break;
        default: assert(false);
      }
      assert(error == ApiRequestError::invalid_argument);
      assert(time.calls == calls);
      assert_reset(request);
      for (const auto byte : output) assert(byte == 0xA5);
    };
    ProfiledApiContext invalid = v1;
    invalid.profile = static_cast<AccountProfile>(99);
    for (int kind = 0; kind < 5; ++kind) rejected(invalid, kind);
    for (const char* client : {static_cast<const char*>(nullptr), "", "\xFF"}) {
      invalid = v1; invalid.client_operator_id = client;
      for (int kind = 0; kind < 5; ++kind) rejected(invalid, kind);
    }
    v2.client_operator_id = nullptr;
    assert(build_profiled_set_aircon_stat_request(v2, "aircon-two", {raw.data(), raw.size()}, &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
    assert(body_text(request).find("\"operatorId\":\"mac-two\"") != std::string::npos);
    assert(build_profiled_update_account_info_request(v2, "aircon-two", "UTC", &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
    assert(build_profiled_delete_account_info_request(v2, "aircon-two", &time, {output.data(), output.size()}, &request) == ApiRequestError::none);
    v1.module_mac_address = "\xFF";
    assert(device(v1) == v1_device);
    assert(read(v1, "aircon-one") == v1_read);
  }
  {
    using namespace wfrac_api;
    FakeTimeProvider clock;
    clock.sample = {123, TimeQuality::trusted};
    std::array<uint8_t, 1024> buffer{};
    ApiRequestView request{};
    const auto raw = valid_aircon_stat();
    ProfiledApiContext c{AccountProfile::v2, "device", "client", "MaC"};
    assert(build_profiled_get_device_info_request(c, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"1.0\",\"command\":\"getDeviceInfo\",\"deviceId\":\"device\",\"operatorId\":\"client\",\"timestamp\":123}");
    assert(build_profiled_get_aircon_stat_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"1.0\",\"command\":\"getAirconStat\",\"deviceId\":\"device\",\"operatorId\":\"client\",\"timestamp\":123,\"contents\":{\"airconId\":\"aircon\"}}");
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {raw.data(), raw.size()}, &clock,
                                                   {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    const auto v2_set = body_text(request);
    assert(v2_set == "{\"apiVer\":\"2.0\",\"command\":\"setAirconStat\",\"deviceId\":\"device\",\"operatorId\":\"MaC\",\"timestamp\":123,\"opemode\":0,\"contents\":{\"airconId\":\"aircon\",\"airconStat\":\"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAAAAAAAAAAAAAAAAAAAAAAAGGz\"}}");
    assert(v2_set.find("\"apiVer\":\"2.0\"") != std::string::npos);
    assert(v2_set.find("\"operatorId\":\"MaC\"") != std::string::npos);
    assert(v2_set.find(",\"opemode\":0,\"contents\":") != std::string::npos);
    const auto size = request.body.size;
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {raw.data(), raw.size()}, &clock,
                                                   {buffer.data(), size}, &request) == ApiRequestError::none);
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {raw.data(), raw.size()}, &clock,
                                                   {buffer.data(), size - 1U}, &request) == ApiRequestError::output_too_small);
    assert_reset(request);
    assert(build_profiled_update_account_info_request(c, "aircon", "UTC", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"2.0\",\"command\":\"updateAccountInfo\",\"deviceId\":\"device\",\"operatorId\":\"MaC\",\"timestamp\":123,\"contents\":{\"accountId\":\"MaC\",\"airconId\":\"aircon\",\"remote\":0,\"timezone\":\"UTC\"}}");
    const auto update_size = request.body.size;
    assert(build_profiled_update_account_info_request(c, "aircon", "UTC", &clock, {buffer.data(), update_size}, &request) == ApiRequestError::none);
    assert(build_profiled_update_account_info_request(c, "aircon", "UTC", &clock, {buffer.data(), update_size - 1U}, &request) == ApiRequestError::output_too_small);
    assert_reset(request);
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"2.0\",\"command\":\"deleteAccountInfo\",\"deviceId\":\"device\",\"operatorId\":\"MaC\",\"timestamp\":123,\"contents\":{\"accountId\":\"MaC\",\"airconId\":\"aircon\"}}");
    const auto delete_size = request.body.size;
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), delete_size}, &request) == ApiRequestError::none);
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), delete_size - 1U}, &request) == ApiRequestError::output_too_small);
    assert_reset(request);
    c.client_operator_id = nullptr;
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    c.client_operator_id = "client";
    c.module_mac_address = "ma\"c";
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request).find("ma\\\"c") != std::string::npos);
    c.module_mac_address = "\xFF";
    const auto utf_before = clock.calls;
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_argument);
    assert(clock.calls == utf_before); assert_reset(request);
    c.module_mac_address = "MaC";
    c.profile = AccountProfile::v1; c.module_mac_address = nullptr;
    assert(build_profiled_update_account_info_request(c, "aircon", "UTC", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"1.0\",\"command\":\"updateAccountInfo\",\"deviceId\":\"device\",\"operatorId\":\"client\",\"timestamp\":123,\"contents\":{\"accountId\":\"client\",\"airconId\":\"aircon\",\"remote\":0,\"timezone\":\"UTC\"}}");
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"1.0\",\"command\":\"deleteAccountInfo\",\"deviceId\":\"device\",\"operatorId\":\"client\",\"timestamp\":123,\"contents\":{\"accountId\":\"client\",\"airconId\":\"aircon\"}}");
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {raw.data(), raw.size()}, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request) == "{\"apiVer\":\"1.0\",\"command\":\"setAirconStat\",\"deviceId\":\"device\",\"operatorId\":\"client\",\"timestamp\":123,\"contents\":{\"airconId\":\"aircon\",\"airconStat\":\"AAAAAAAAAAAAAAAAAAAAAAAAAGGzAAAAAAAAAAAAAAAAAAAAAAAAAGGz\"}}");
    assert(body_text(request).find("opemode") == std::string::npos);
    assert(aircon_stat_base64(body_text(request)) == aircon_stat_base64(v2_set));
    auto broken = raw;
    broken[0] ^= 1U;
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {broken.data(), broken.size()}, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_aircon_stat);
    assert_reset(request);
    broken = raw; broken[21] ^= 1U;
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {broken.data(), broken.size()}, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_aircon_stat);
    assert_reset(request);
    c.profile = AccountProfile::unknown;
    const auto before = clock.calls;
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {raw.data(), raw.size()}, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_argument);
    assert(clock.calls == before); assert_reset(request);
    assert(build_profiled_update_account_info_request(c, "aircon", "UTC", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_argument);
    assert(clock.calls == before); assert_reset(request);
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_argument);
    assert(clock.calls == before); assert_reset(request);
    assert(build_profiled_get_device_info_request(c, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(build_profiled_get_aircon_stat_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request).find("\"operatorId\":\"client\"") != std::string::npos);
    c.profile = static_cast<AccountProfile>(99);
    const auto invalid_before = clock.calls;
    assert(build_profiled_get_device_info_request(c, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_argument);
    assert(clock.calls == invalid_before); assert_reset(request);
    c.profile = AccountProfile::v2; c.module_mac_address = nullptr;
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_argument);
    assert(clock.calls == invalid_before); assert_reset(request);
    c.module_mac_address = "";
    assert(build_profiled_set_aircon_stat_request(c, "aircon", {raw.data(), raw.size()}, &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_argument);
    assert(clock.calls == invalid_before); assert_reset(request);
    c.module_mac_address = "MaC"; c.client_operator_id = nullptr;
    clock.sample = {2147483648LL, TimeQuality::trusted};
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::none);
    assert(body_text(request).find("\"timestamp\":2147483648") != std::string::npos);
    clock.sample = {1, TimeQuality::unavailable};
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::time_unavailable);
    assert_reset(request);
    clock.sample = {0, TimeQuality::trusted};
    assert(build_profiled_delete_account_info_request(c, "aircon", &clock, {buffer.data(), buffer.size()}, &request) == ApiRequestError::invalid_timestamp);
    assert_reset(request);
  }
  {
    using namespace wfrac_api;
    using P = AccountProfile;
    using B = FirmwareBranch;
    FirmwareMetadata m{B::wf_rac, true, 1, "010", "131"};
    assert(decide_account_profile(m).profile == P::v1);
    m.mcu = "142";
    assert(decide_account_profile(m).profile == P::v2);
    m.branch = B::wf_rac_https; m.wireless = "033"; m.mcu = "222";
    assert(decide_account_profile(m).profile == P::v2);
    m.raw_model = 3; m.wireless = "039"; m.mcu = "222";
    assert(decide_account_profile(m).profile == P::v1);
    m.mcu = "100";
    assert(decide_account_profile(m).profile == P::v1);
    m.wireless = "040"; m.mcu = {};
    assert(decide_account_profile(m).profile == P::v2);
    m.raw_model = 0; m.wireless = {};
    for (const auto& item : std::array<std::pair<const char*, P>, 8>{{
             {"139", P::v1}, {"140", P::v2}, {"199", P::v2}, {"200", P::v1},
             {"219", P::v1}, {"220", P::v2}, {"299", P::v2}, {"300", P::v1}}}) {
      m.mcu = item.first;
      assert(decide_account_profile(m).profile == item.second);
    }
    m.raw_model = 64; m.mcu = "140";
    assert(decide_account_profile(m).profile == P::v2);
    m.branch = B::wcbn4612l; m.wireless = "054"; m.mcu = "999"; m.raw_model = 3;
    assert(decide_account_profile(m).profile == P::v2);
    m.raw_model = 1;
    assert(decide_account_profile(m).profile == P::unknown);
    m.branch = B::wf_rac; m.wireless = "010"; m.mcu = "142"; m.raw_model = 3;
    assert(decide_account_profile(m).profile == P::unknown);
    m.branch = B::unknown;
    assert(decide_account_profile(m).profile == P::unknown);
    m.branch = B::wf_rac; m.has_raw_model = false;
    assert(decide_account_profile(m).profile == P::unknown);
    m.has_raw_model = true; m.raw_model = 255;
    assert(decide_account_profile(m).profile == P::unknown);
    m.raw_model = 1; m.wireless = {};
    for (const char* invalid : {"", "-1", "+1", " 140", "140 ", "140x", "65536", "000001"}) {
      m.mcu = invalid;
      assert(decide_account_profile(m).profile == P::unknown);
    }
    m.mcu = "00140";
    const auto first = decide_account_profile(m);
    m.mcu = "131";
    const auto second = decide_account_profile(m);
    assert(first.profile == P::v2 && first.metadata.mcu == "00140");
    assert(second.profile == P::v1 && second.metadata.mcu == "131");
    assert(ProfileDecision{}.profile == P::unknown);
  }
  {
    FakeTimeProvider time;
    time.sample = {1700000000, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_get_device_info_request(kContext, &time, {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    assert(std::strcmp(request.path, "/beaver/command/getDeviceInfo") == 0 && time.calls == 1U);
    assert(request.timestamp == 1700000000 && request.time_quality == wfrac_api::TimeQuality::trusted);
    const std::string body = body_text(request);
    assert(body == "{\"apiVer\":\"1.0\",\"command\":\"getDeviceInfo\",\"deviceId\":\"device\",\"operatorId\":\"operator\",\"timestamp\":1700000000}");
    assert(body.find("contents") == std::string::npos);
  }

  {
    FakeTimeProvider time;
    time.sample = {5000000000LL, wfrac_api::TimeQuality::estimated};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_get_aircon_stat_request(kContext, "aircon", &time, {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    assert(std::strcmp(request.path, "/beaver/command/getAirconStat") == 0 && time.calls == 1U);
    assert(request.timestamp == 5000000000LL && request.time_quality == wfrac_api::TimeQuality::estimated);
    const std::string body = body_text(request);
    assert(body.find("\"timestamp\":5000000000") != std::string::npos);
    assert(body.find("\"contents\":{\"airconId\":\"aircon\"}") != std::string::npos);
    assert(body.find("airconStat") == std::string::npos);
  }

  for (const auto sample : {wfrac_api::TimeSample{0, wfrac_api::TimeQuality::trusted},
                            wfrac_api::TimeSample{0, wfrac_api::TimeQuality::estimated},
                            wfrac_api::TimeSample{100, wfrac_api::TimeQuality::unavailable}}) {
    FakeTimeProvider time;
    time.sample = sample;
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{"stale", {output.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    const auto result = wfrac_api::build_get_device_info_request(kContext, &time, {output.data(), output.size()}, &request);
    assert(result == (sample.quality == wfrac_api::TimeQuality::unavailable ? wfrac_api::ApiRequestError::time_unavailable
                                                                             : wfrac_api::ApiRequestError::invalid_timestamp));
    assert(time.calls == 1U);
    assert_reset(request);
  }

  {
    FakeTimeProvider time;
    time.sample = {100, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    const wfrac_api::ApiClientContext invalid{nullptr, "device", "operator"};
    assert(wfrac_api::build_get_device_info_request(invalid, &time, {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::invalid_argument);
    assert(wfrac_api::build_get_aircon_stat_request(kContext, "", &time, {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::invalid_argument);
    assert(time.calls == 0U);
  }

  {
    const char api_version[] = {'1', '"', '\\', '\0'};
    const char device_id[] = {'d', '\n', '\t', '\x01', 'x', '\0'};
    const char operator_id[] = {'o', '\r', '\b', '\f', '\0'};
    const wfrac_api::ApiClientContext escaped{api_version, device_id, operator_id};
    FakeTimeProvider time;
    time.sample = {123, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_get_device_info_request(escaped, &time, {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    assert(body_text(request) ==
           "{\"apiVer\":\"1\\\"\\\\\",\"command\":\"getDeviceInfo\",\"deviceId\":\"d\\n\\t\\u0001x\",\"operatorId\":\"o\\r\\b\\f\",\"timestamp\":123}");
  }

  {
    const std::string api_version = "1.0-\xC3\xA9";
    const std::string device_id = "dev-\xE4\xB8\xAD\xE6\x96\x87";
    const std::string operator_id = "op-\xC3\xA9";
    const std::string aircon_id = "ac-\xE5\x8F\xb0";
    const std::string timezone = "Asia/\xE5\x8F\xb0pei";
    const wfrac_api::ApiClientContext context{api_version.c_str(), device_id.c_str(), operator_id.c_str()};
    FakeTimeProvider time;
    time.sample = {123, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 512> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_update_account_info_request(context, aircon_id.c_str(), timezone.c_str(), &time,
                                                        {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    const std::string body = body_text(request);
    assert(body.find(api_version) != std::string::npos && body.find(device_id) != std::string::npos &&
           body.find(operator_id) != std::string::npos && body.find(aircon_id) != std::string::npos &&
           body.find(timezone) != std::string::npos);
  }

  {
    const std::array<std::string, 5> malformed = {
        std::string("\xC3\x28", 2), std::string("\xE2\x82", 2), std::string("\xC0\xAF", 2),
        std::string("\xED\xA0\x80", 3), std::string("\xF4\x90\x80\x80", 4)};
    for (const std::string& value : malformed) {
      const wfrac_api::ApiClientContext context{value.c_str(), "device", "operator"};
      FakeTimeProvider time;
      time.sample = {123, wfrac_api::TimeQuality::trusted};
      std::array<uint8_t, 256> output{};
      wfrac_api::ApiRequestView request{"stale", {output.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
      assert(wfrac_api::build_get_device_info_request(context, &time, {output.data(), output.size()}, &request) ==
             wfrac_api::ApiRequestError::invalid_argument);
      assert(time.calls == 0U);
      assert_reset(request);
    }
    for (const std::string& value : malformed) {
      const wfrac_api::ApiClientContext context{"1.0", "device", "operator"};
      FakeTimeProvider time;
      time.sample = {123, wfrac_api::TimeQuality::trusted};
      std::array<uint8_t, 256> output{};
      wfrac_api::ApiRequestView request{};
      assert(wfrac_api::build_get_aircon_stat_request(context, value.c_str(), &time,
                                                      {output.data(), output.size()}, &request) ==
             wfrac_api::ApiRequestError::invalid_argument);
      assert(time.calls == 0U);
    }
    for (const std::string& value : malformed) {
      const wfrac_api::ApiClientContext context{"1.0", "device", "operator"};
      FakeTimeProvider time;
      time.sample = {123, wfrac_api::TimeQuality::trusted};
      std::array<uint8_t, 256> output{};
      wfrac_api::ApiRequestView request{};
      assert(wfrac_api::build_update_account_info_request(context, "ac", value.c_str(), &time,
                                                          {output.data(), output.size()}, &request) ==
             wfrac_api::ApiRequestError::invalid_argument);
      assert(time.calls == 0U);
    }
  }

  {
    const auto raw = valid_aircon_stat();
    FakeTimeProvider time;
    time.sample = {200, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 512> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_set_aircon_stat_request(kContext, "aircon", {raw.data(), raw.size()}, &time,
                                                    {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    assert(std::strcmp(request.path, "/beaver/command/setAirconStat") == 0 && time.calls == 1U);
    const std::string encoded = aircon_stat_base64(body_text(request));
    std::vector<uint8_t> decoded(raw.size());
    std::size_t decoded_size = 0;
    assert(wfrac_protocol::base64_decode({reinterpret_cast<const uint8_t*>(encoded.data()), encoded.size()},
                                         {decoded.data(), decoded.size()}, &decoded_size) ==
           wfrac_protocol::Base64Error::none);
    assert(decoded_size == raw.size() && std::memcmp(decoded.data(), raw.data(), raw.size()) == 0);
  }

  {
    const auto raw = valid_aircon_stat();
    const std::array<std::vector<uint8_t>, 3> malformed{{std::vector<uint8_t>{0U},
                                                           std::vector<uint8_t>(raw.begin(), raw.end()),
                                                           std::vector<uint8_t>(raw.begin(), raw.end())}};
    auto bad_command = malformed[1];
    auto bad_receive = malformed[2];
    bad_command[19] ^= 0x01U;
    bad_receive[40] ^= 0x01U;
    const std::vector<uint8_t>* const candidates[] = {&malformed[0], &bad_command, &bad_receive};
    for (const auto* candidate : candidates) {
      FakeTimeProvider time;
      time.sample = {200, wfrac_api::TimeQuality::trusted};
      std::array<uint8_t, 256> output{};
      wfrac_api::ApiRequestView request{};
      assert(wfrac_api::build_set_aircon_stat_request(kContext, "aircon", {candidate->data(), candidate->size()}, &time,
                                                      {output.data(), output.size()}, &request) ==
             wfrac_api::ApiRequestError::invalid_aircon_stat);
      assert(time.calls == 0U);
      assert_reset(request);
    }
  }

  {
    FakeTimeProvider first_time;
    first_time.sample = {300, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> large_output{};
    wfrac_api::ApiRequestView first{};
    assert(wfrac_api::build_get_aircon_stat_request(kContext, "aircon", &first_time,
                                                    {large_output.data(), large_output.size()}, &first) ==
           wfrac_api::ApiRequestError::none);
    std::vector<uint8_t> exact(first.body.size);
    FakeTimeProvider exact_time;
    exact_time.sample = {300, wfrac_api::TimeQuality::trusted};
    wfrac_api::ApiRequestView exact_request{};
    assert(wfrac_api::build_get_aircon_stat_request(kContext, "aircon", &exact_time, {exact.data(), exact.size()},
                                                    &exact_request) == wfrac_api::ApiRequestError::none);
    std::vector<uint8_t> short_buffer(first.body.size - 1U);
    FakeTimeProvider short_time;
    short_time.sample = {300, wfrac_api::TimeQuality::trusted};
    wfrac_api::ApiRequestView short_request{"stale", {short_buffer.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    assert(wfrac_api::build_get_aircon_stat_request(kContext, "aircon", &short_time,
                                                    {short_buffer.data(), short_buffer.size()}, &short_request) ==
           wfrac_api::ApiRequestError::output_too_small);
    assert(short_time.calls == 1U);
    assert_reset(short_request);
  }

  {
    const wfrac_api::ApiClientContext context{"1.0", "dev", "op"};
    FakeTimeProvider time;
    time.sample = {1770000000, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_update_account_info_request(context, "ac", "Asia/Taipei", &time,
                                                        {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    assert(std::strcmp(request.path, "/beaver/command/updateAccountInfo") == 0 && time.calls == 1U);
    assert(body_text(request) ==
           "{\"apiVer\":\"1.0\",\"command\":\"updateAccountInfo\",\"deviceId\":\"dev\",\"operatorId\":\"op\",\"timestamp\":1770000000,\"contents\":{\"accountId\":\"op\",\"airconId\":\"ac\",\"remote\":0,\"timezone\":\"Asia/Taipei\"}}");
    assert(body_text(request).find("\"accountId\":\"dev\"") == std::string::npos);
  }

  {
    const wfrac_api::ApiClientContext context{"1.0", "dev", "op"};
    FakeTimeProvider time;
    time.sample = {5000000000LL, wfrac_api::TimeQuality::estimated};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_delete_account_info_request(context, "ac", &time, {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    assert(std::strcmp(request.path, "/beaver/command/deleteAccountInfo") == 0 && time.calls == 1U);
    const std::string body = body_text(request);
    assert(body ==
           "{\"apiVer\":\"1.0\",\"command\":\"deleteAccountInfo\",\"deviceId\":\"dev\",\"operatorId\":\"op\",\"timestamp\":5000000000,\"contents\":{\"accountId\":\"op\",\"airconId\":\"ac\"}}");
    assert(request.time_quality == wfrac_api::TimeQuality::estimated);
    assert(body.find("remote") == std::string::npos && body.find("timezone") == std::string::npos);
  }

  {
    const char operator_id[] = {'o', '"', '\\', '\n', '\t', '\x01', '\0'};
    const char aircon_id[] = {'a', '"', '\\', '\n', '\t', '\x01', '\0'};
    const char timezone[] = {'z', '"', '\\', '\n', '\t', '\x01', '\0'};
    const wfrac_api::ApiClientContext context{"1.0", "dev", operator_id};
    FakeTimeProvider time;
    time.sample = {1, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_update_account_info_request(context, aircon_id, timezone, &time,
                                                        {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::none);
    assert(body_text(request).find("\"accountId\":\"o\\\"\\\\\\n\\t\\u0001\"") != std::string::npos);
    assert(body_text(request).find("\"airconId\":\"a\\\"\\\\\\n\\t\\u0001\"") != std::string::npos);
    assert(body_text(request).find("\"timezone\":\"z\\\"\\\\\\n\\t\\u0001\"") != std::string::npos);
  }

  {
    FakeTimeProvider time;
    time.sample = {1, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> output{};
    wfrac_api::ApiRequestView request{};
    assert(wfrac_api::build_update_account_info_request(kContext, nullptr, "UTC", &time, {output.data(), output.size()},
                                                        &request) == wfrac_api::ApiRequestError::invalid_argument);
    assert(wfrac_api::build_update_account_info_request(kContext, "ac", "", &time, {output.data(), output.size()},
                                                        &request) == wfrac_api::ApiRequestError::invalid_argument);
    assert(wfrac_api::build_delete_account_info_request(kContext, "", &time, {output.data(), output.size()}, &request) ==
           wfrac_api::ApiRequestError::invalid_argument);
    assert(time.calls == 0U);
  }

  {
    FakeTimeProvider initial_time;
    initial_time.sample = {2, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> large{};
    wfrac_api::ApiRequestView initial{};
    assert(wfrac_api::build_update_account_info_request(kContext, "ac", "UTC", &initial_time, {large.data(), large.size()},
                                                        &initial) == wfrac_api::ApiRequestError::none);
    std::vector<uint8_t> exact(initial.body.size);
    FakeTimeProvider exact_time;
    exact_time.sample = {2, wfrac_api::TimeQuality::trusted};
    wfrac_api::ApiRequestView exact_request{};
    assert(wfrac_api::build_update_account_info_request(kContext, "ac", "UTC", &exact_time, {exact.data(), exact.size()},
                                                        &exact_request) == wfrac_api::ApiRequestError::none);
    std::vector<uint8_t> short_buffer(initial.body.size - 1U);
    FakeTimeProvider short_time;
    short_time.sample = {2, wfrac_api::TimeQuality::trusted};
    wfrac_api::ApiRequestView short_request{"stale", {short_buffer.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    assert(wfrac_api::build_update_account_info_request(kContext, "ac", "UTC", &short_time,
                                                        {short_buffer.data(), short_buffer.size()}, &short_request) ==
           wfrac_api::ApiRequestError::output_too_small);
    assert_reset(short_request);
  }

  {
    FakeTimeProvider initial_time;
    initial_time.sample = {2, wfrac_api::TimeQuality::trusted};
    std::array<uint8_t, 256> large{};
    wfrac_api::ApiRequestView initial{};
    assert(wfrac_api::build_delete_account_info_request(kContext, "ac", &initial_time, {large.data(), large.size()}, &initial) ==
           wfrac_api::ApiRequestError::none);
    std::vector<uint8_t> exact(initial.body.size);
    FakeTimeProvider exact_time;
    exact_time.sample = {2, wfrac_api::TimeQuality::trusted};
    wfrac_api::ApiRequestView exact_request{};
    assert(wfrac_api::build_delete_account_info_request(kContext, "ac", &exact_time, {exact.data(), exact.size()},
                                                        &exact_request) == wfrac_api::ApiRequestError::none);
    std::vector<uint8_t> short_buffer(initial.body.size - 1U);
    FakeTimeProvider short_time;
    short_time.sample = {2, wfrac_api::TimeQuality::trusted};
    wfrac_api::ApiRequestView short_request{"stale", {short_buffer.data(), 1U}, 1, wfrac_api::TimeQuality::trusted};
    assert(wfrac_api::build_delete_account_info_request(kContext, "ac", &short_time,
                                                        {short_buffer.data(), short_buffer.size()}, &short_request) ==
           wfrac_api::ApiRequestError::output_too_small);
    assert_reset(short_request);
  }

  return 0;
}
