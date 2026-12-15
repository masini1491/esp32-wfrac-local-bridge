#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

#include "wfrac_api/api_request.hpp"
#include "wfrac_api/api_response.hpp"
#include "wfrac_transport/transport.hpp"

namespace wfrac_client {

namespace binding_detail {
constexpr uint64_t next_generation(uint64_t current) {
  return current == std::numeric_limits<uint64_t>::max() ? current : current + 1U;
}
}  // namespace binding_detail

enum class BindingError { none, invalid_binding, endpoint_mismatch, transport, http, envelope, result,
                          identity, parser, capacity, request };

// Caller keeps host and client IDs immutable and all storage alive until reset.
// Caller serializes calls and associates responses with the corresponding endpoint.
// Buffers and response input must not overlap. Association is not authentication.
struct BindingEndpoint { const char* host = nullptr; uint16_t port = 0; };
struct BindingScratch {
  wfrac_protocol::MutableByteView status_id{}, base64{}, raw{}, firm{}, wireless{}, mcu{};
};

class ProfiledDeviceBinding {
 public:
  ProfiledDeviceBinding() = default;
  ProfiledDeviceBinding(const ProfiledDeviceBinding&) = delete;
  ProfiledDeviceBinding& operator=(const ProfiledDeviceBinding&) = delete;

  bool initialize(BindingEndpoint endpoint, const char* device, const char* client,
                  wfrac_protocol::MutableByteView aircon, wfrac_protocol::MutableByteView mac) {
    reset();
    if (!endpoint.host || !*endpoint.host || !endpoint.port || !device || !*device || !client || !*client ||
        !aircon.data || !aircon.size || !mac.data || !mac.size) return false;
    endpoint_ = endpoint; device_ = device; client_ = client; aircon_ = aircon; mac_ = mac;
    aircon_.data[0] = 0; mac_.data[0] = 0; initialized_ = true;
    return true;
  }
  void reset() {
    clear_identity(); endpoint_ = {}; device_ = nullptr; client_ = nullptr; aircon_ = {}; mac_ = {};
    initialized_ = false;
  }
  bool bootstrapped() const { return bootstrap_; }
  wfrac_api::AccountProfile profile() const { return profile_; }
  uint64_t identity_generation() const { return generation_; }
  void invalidate_profile() { profile_ = wfrac_api::AccountProfile::unknown; }
  BindingError admit_write(BindingEndpoint endpoint) const {
    if (!same_endpoint(endpoint)) return BindingError::endpoint_mismatch;
    if (!bootstrap_ || profile_ == wfrac_api::AccountProfile::unknown ||
        (profile_ == wfrac_api::AccountProfile::v2 && !has_mac_)) return BindingError::invalid_binding;
    return BindingError::none;
  }

  BindingError adopt_bootstrap(BindingEndpoint endpoint, wfrac_transport::TransportError transport,
                               int http, wfrac_protocol::ByteView body, std::size_t capacity) {
    clear_identity();
    wfrac_api::ApiResponseEnvelopeView response{};
    const auto status = envelope(endpoint, transport, http, body, capacity, "getDeviceInfo", &response);
    if (status != BindingError::none) return status;
    wfrac_api::GetDeviceInfoContents parsed{};
    const auto error = wfrac_api::parse_get_device_info_contents(response.contents_json, aircon_, mac_, &parsed);
    if (error != wfrac_api::ApiResponseError::none) { clear_identity(); return map_parser(error); }
    aircon_size_ = parsed.aircon_id_size; bootstrap_ = true; has_mac_ = parsed.has_mac_address; return BindingError::none;
  }
  BindingError adopt_status(BindingEndpoint endpoint, wfrac_transport::TransportError transport,
                            int http, wfrac_protocol::ByteView body, std::size_t capacity, BindingScratch scratch) {
    return adopt_status(endpoint, transport, http, body, capacity, scratch, nullptr);
  }
  // Output views borrow scratch.raw until the caller reuses that storage.
  BindingError adopt_status(BindingEndpoint endpoint, wfrac_transport::TransportError transport,
                            int http, wfrac_protocol::ByteView body, std::size_t capacity, BindingScratch scratch,
                            wfrac_api::GetAirconStatContents* output) {
    if (output) *output = {};
    profile_ = wfrac_api::AccountProfile::unknown;
    if (!initialized_ || !bootstrap_) return BindingError::invalid_binding;
    wfrac_api::ApiResponseEnvelopeView response{};
    const auto status = envelope(endpoint, transport, http, body, capacity, "getAirconStat", &response);
    if (status != BindingError::none) return status;
    wfrac_api::ProfiledAirconStatContents parsed{};
    const auto error = wfrac_api::parse_profiled_get_aircon_stat_contents(
        response.contents_json, scratch.status_id, scratch.base64, scratch.raw,
        scratch.firm, scratch.wireless, scratch.mcu, &parsed);
    if (error != wfrac_api::ApiResponseError::none) return map_parser(error);
    if (!parsed.state.has_aircon_id) return BindingError::identity;
    if (parsed.state.aircon_id_size != aircon_size_ ||
        std::memcmp(scratch.status_id.data, aircon_.data, aircon_size_) != 0) {
      clear_identity(); return BindingError::identity;
    }
    profile_ = parsed.decision.profile;
    if (output) *output = parsed.state;
    return BindingError::none;
  }
  BindingError build_device_info(BindingEndpoint endpoint, wfrac_api::ITimeProvider* time,
                                 wfrac_protocol::MutableByteView output, wfrac_api::ApiRequestView* request) const {
    if (request) *request = {};
    if (!same_endpoint(endpoint)) return BindingError::endpoint_mismatch;
    return request_result(wfrac_api::build_profiled_get_device_info_request(context(), time, output, request));
  }
  BindingError build_status(BindingEndpoint endpoint, wfrac_api::ITimeProvider* time,
                            wfrac_protocol::MutableByteView output, wfrac_api::ApiRequestView* request) const {
    if (request) *request = {};
    if (!same_endpoint(endpoint)) return BindingError::endpoint_mismatch;
    if (!bootstrap_) return BindingError::invalid_binding;
    return request_result(wfrac_api::build_profiled_get_aircon_stat_request(
        context(), reinterpret_cast<const char*>(aircon_.data), time, output, request));
  }
  BindingError build_set(BindingEndpoint endpoint, wfrac_protocol::ByteView raw, wfrac_api::ITimeProvider* time,
                         wfrac_protocol::MutableByteView output, wfrac_api::ApiRequestView* request) const {
    if (request) *request = {};
    const auto admission = admit_write(endpoint);
    if (admission != BindingError::none) return admission;
    return request_result(wfrac_api::build_profiled_set_aircon_stat_request(
        context(), reinterpret_cast<const char*>(aircon_.data), raw, time, output, request));
  }

 private:
  void clear_identity() {
    generation_ = binding_detail::next_generation(generation_);
    if (aircon_.data && aircon_.size) aircon_.data[0] = 0;
    if (mac_.data && mac_.size) mac_.data[0] = 0;
    aircon_size_ = 0U; bootstrap_ = false; has_mac_ = false; profile_ = wfrac_api::AccountProfile::unknown;
  }
  bool same_endpoint(BindingEndpoint endpoint) const {
    return initialized_ && generation_ != std::numeric_limits<uint64_t>::max() &&
           endpoint.host && endpoint.port == endpoint_.port &&
           std::strcmp(endpoint.host, endpoint_.host) == 0;
  }
  BindingError envelope(BindingEndpoint endpoint, wfrac_transport::TransportError transport, int http,
                        wfrac_protocol::ByteView body, std::size_t capacity, const char* command,
                        wfrac_api::ApiResponseEnvelopeView* response) {
    if (!same_endpoint(endpoint)) return BindingError::endpoint_mismatch;
    if (transport != wfrac_transport::TransportError::none) return BindingError::transport;
    if (http != 200) return BindingError::http;
    if (body.size > capacity || (body.size && !body.data)) return BindingError::capacity;
    const auto error = wfrac_api::parse_api_response_envelope(body, command, response);
    if (error != wfrac_api::ApiResponseError::none || !response->has_contents) return BindingError::envelope;
    if (response->result != 0) return BindingError::result;
    return BindingError::none;
  }
  static BindingError map_parser(wfrac_api::ApiResponseError e) {
    return e == wfrac_api::ApiResponseError::output_too_small ? BindingError::capacity : BindingError::parser;
  }
  static BindingError request_result(wfrac_api::ApiRequestError e) {
    return e == wfrac_api::ApiRequestError::none ? BindingError::none : BindingError::request;
  }
  wfrac_api::ProfiledApiContext context() const {
    return {profile_, device_, client_, has_mac_ ? reinterpret_cast<const char*>(mac_.data) : nullptr};
  }
  BindingEndpoint endpoint_{};
  const char* device_ = nullptr;
  const char* client_ = nullptr;
  wfrac_protocol::MutableByteView aircon_{}, mac_{};
  std::size_t aircon_size_ = 0U;
  uint64_t generation_ = 0U;
  bool initialized_ = false, bootstrap_ = false, has_mac_ = false;
  wfrac_api::AccountProfile profile_ = wfrac_api::AccountProfile::unknown;
};
}  // namespace wfrac_client
