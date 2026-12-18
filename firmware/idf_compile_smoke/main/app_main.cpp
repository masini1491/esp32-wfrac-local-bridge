#include <type_traits>
#include <array>
#include <limits>

#include "esp_timer.h"

#include "wfrac_transport_espidf/error_classifier.hpp"
#include "wfrac_transport_espidf/esp_http_transport.hpp"
#include "wfrac_client/control_verification.hpp"
#include "wfrac_client/request_executor.hpp"
#include "wfrac_client/runtime_orchestrator.hpp"
#include "wfrac_api/api_response.hpp"
#include "wfrac_device_model/protocol_observation.hpp"
#include "wfrac_device_model/extended_observation.hpp"
#include "wfrac_time_espidf/esp_system_time_provider.hpp"
#include "wfrac_matter_adapter/rac_mapping.hpp"
#include "wfrac_persistence_espidf/nvs_persistence.hpp"
#include "wfrac_protocol/aircon_state.hpp"
#include "wfrac_protocol/operation_data.hpp"
#include "private_attempt_storage.hpp"

using wfrac_transport::TransportError;
using wfrac_transport_espidf::EspHttpFailureEvidence;
using wfrac_transport_espidf::classify_esp_http_failure;

constexpr char kPem[] = "-----BEGIN CERTIFICATE-----\nX\n-----END CERTIFICATE-----\n";
constexpr char kEmptyPem[] = "";
constexpr char kPemWithoutTerminator[] = {'P', 'E', 'M'};
constexpr char kPemWithEmbeddedNul[] = {'P', '\0', 'E', 'M', '\0'};

static_assert(classify_esp_http_failure({ESP_OK, 0, ESP_FAIL, -1, 1}) == TransportError::none);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_OK, 0, 1}) == TransportError::tls_identity_failure);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_FAIL}) == TransportError::tls_failure);
static_assert(classify_esp_http_failure({ESP_ERR_HTTP_READ_TIMEOUT}) == TransportError::timeout);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT}) ==
              TransportError::timeout);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME}) ==
              TransportError::connection_failure);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_ERR_ESP_TLS_CANNOT_CREATE_SOCKET}) ==
              TransportError::connection_failure);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST}) ==
              TransportError::connection_failure);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED}) ==
              TransportError::tls_failure);
static_assert(classify_esp_http_failure({ESP_ERR_HTTP_INVALID_TRANSPORT, 0, ESP_FAIL}) ==
              TransportError::invalid_argument);
static_assert(classify_esp_http_failure({ESP_ERR_HTTP_INVALID_TRANSPORT}) == TransportError::invalid_argument);
static_assert(classify_esp_http_failure({ESP_ERR_HTTP_CONNECT}) != TransportError::scheme_mismatch);
static_assert(classify_esp_http_failure({ESP_FAIL, 0, ESP_OK, 0, 1}) != TransportError::scheme_mismatch);
static_assert(wfrac_transport_espidf::EspTlsVerificationConfig{kPem, 0U, nullptr}.has_valid_pem_certificate());
static_assert(wfrac_transport_espidf::EspTlsVerificationConfig{kPem, sizeof(kPem), nullptr}
                  .has_valid_pem_certificate());
static_assert(wfrac_transport_espidf::EspTlsVerificationConfig{kPem, sizeof(kPem), nullptr}.esp_idf_cert_len() ==
              0U);
static_assert(!wfrac_transport_espidf::EspTlsVerificationConfig{kPemWithoutTerminator,
                                                                 sizeof(kPemWithoutTerminator), nullptr}
                   .has_valid_pem_certificate());
static_assert(!wfrac_transport_espidf::EspTlsVerificationConfig{kPemWithEmbeddedNul,
                                                                 sizeof(kPemWithEmbeddedNul), nullptr}
                   .has_valid_pem_certificate());
static_assert(!wfrac_transport_espidf::EspTlsVerificationConfig{nullptr, 0U, nullptr}.has_valid_pem_certificate());
static_assert(!wfrac_transport_espidf::EspTlsVerificationConfig{kEmptyPem, 0U, nullptr}.has_valid_pem_certificate());
static_assert(std::is_base_of_v<wfrac_transport::ITransport, wfrac_transport_espidf::EspHttpTransport>);
static_assert(sizeof(wfrac_client::RequestExecutionReport) >= sizeof(std::size_t));
static_assert(sizeof(wfrac_client::PostWriteVerificationSession) >= sizeof(std::size_t));
static_assert(std::is_default_constructible_v<wfrac_client::RuntimeOrchestrator>);
static_assert(wfrac_client::RuntimeOrchestrator::max_queue_capacity == 4U);
static_assert(sizeof(wfrac_api::ApiResponseEnvelopeView) >= sizeof(int64_t));
static_assert(sizeof(wfrac_api::GetAirconStatContents) >= sizeof(std::size_t));
static_assert(sizeof(wfrac_device_model::ObservationReconciliationResult) >= sizeof(std::size_t));
static_assert(sizeof(wfrac_device_model::ExtendedHvacObservation) >= sizeof(uint8_t));
static_assert(std::is_base_of_v<wfrac_api::ITimeProvider, wfrac_time_espidf::EspSystemTimeProvider>);

static_assert(wfrac_matter_adapter::room_air_conditioner_device_type == 0x0072U);
static_assert(wfrac_matter_adapter::room_air_conditioner_device_version == 3U);

// Link coverage only; never called by the inert app_main, no Matter SDK/runtime.
wfrac_matter_adapter::RacObservedAttributes matter_mapping_link_smoke() {
  wfrac_device_model::DeviceState state{};
  std::optional<wfrac_device_model::CommandIntent> intent;
  wfrac_matter_adapter::map_on_off_write(false, &intent);
  wfrac_matter_adapter::map_system_mode_write(0, state, &intent);
  wfrac_matter_adapter::map_setpoint_write(
      wfrac_matter_adapter::SetpointAttribute::occupied_cooling, 2350, state, &intent);
  return wfrac_matter_adapter::project_observed_attributes(state);
}

static_assert(std::is_base_of_v<wfrac_persistence::IPersistence, wfrac_persistence_espidf::NvsPersistence>);

// Compile/link coverage only: NOT called, no initialization or actual NVS access.
wfrac_persistence::PersistenceError persistence_link_smoke() {
  wfrac_persistence_espidf::NvsPersistence store;
  const wfrac_persistence::DeviceKey key{"synthetic"};
  char id[wfrac_persistence::max_operator_id_size + 1U]{};
  std::size_t size = 0;
  auto scheme = wfrac_transport::SchemeKnowledge::unknown;
  wfrac_persistence::TimeCheckpoint checkpoint{};
  store.load_operator_id(key, id, sizeof(id), &size);
  store.store_operator_id(key, {"synthetic", 9U});
  store.erase_operator_id(key);
  store.load_scheme(key, &scheme);
  store.store_scheme(key, wfrac_transport::SchemeKnowledge::https_confirmed);
  store.erase_scheme(key);
  store.load_time_checkpoint(&checkpoint);
  store.store_time_checkpoint({5000000000LL});
  return store.erase_time_checkpoint();
}

extern "C" void app_main(void) {}

// These types and the witness are retained for link inspection only.
// There is no startup path or global owner that invokes them.
struct SmokeHandoffClock {
  std::int64_t sample = 0;
  __attribute__((noinline)) std::int64_t operator()() noexcept { return sample++; }
};
struct SmokeHandoffBackend {
  __attribute__((noinline)) int operator()(int timeout) noexcept { return timeout; }
};

extern "C" __attribute__((noinline)) int wfrac_synchronous_handoff_link_witness() {
  using Slot = wfrac_transport::espidf::PrivateAttemptStorage<16>;
  Slot slot;
  SmokeHandoffClock clock;
  SmokeHandoffBackend backend;
  const auto token = slot.start(16, 0, 10);
  if (!token) return -1;
  // The volatile member pointer retains the actual template specialization.
  auto volatile operation = &Slot::synchronous_operation<SmokeHandoffClock, SmokeHandoffBackend>;
  const auto result = (slot.*operation)(*token, clock, backend);
  return result.value_or(-1);
}

namespace {

class SmokeMonotonicClock final : public wfrac_client::IMonotonicClock {
 public:
  __attribute__((noinline)) uint64_t now_ms() override {
    const int64_t us = esp_timer_get_time();
    // The interface has no error result. Saturate on an invalid signed sample
    // so a subsequent normal sample cannot silently move time backwards.
    return us < 0 ? std::numeric_limits<uint64_t>::max()
                  : static_cast<uint64_t>(us) / 1000U;
  }
};

// Compile/link-only owner. Runtime is last so it is destroyed before its
// borrowed objects and storage. Capacities are synthetic, not device limits.
struct ProfiledSmokeOwner final {
  ProfiledSmokeOwner() = default;
  ProfiledSmokeOwner(const ProfiledSmokeOwner&) = delete;
  ProfiledSmokeOwner& operator=(const ProfiledSmokeOwner&) = delete;
  ProfiledSmokeOwner(ProfiledSmokeOwner&&) = delete;
  ProfiledSmokeOwner& operator=(ProfiledSmokeOwner&&) = delete;

  std::array<uint8_t, 64> aircon{}, mac{}, status_id{};
  std::array<uint8_t, 4096> request{}, response{}, base64{};
  std::array<uint8_t, 1024> raw{}, firm{}, wireless{}, mcu{}, control{};
  wfrac_client::ProfiledDeviceBinding binding{};
  wfrac_transport::SchemeCache scheme{};
  wfrac_device_model::DeviceState state{};
  wfrac_transport_espidf::EspHttpTransport transport{};
  wfrac_time_espidf::EspSystemTimeProvider time{};
  SmokeMonotonicClock clock{};
  wfrac_client::RuntimeOrchestrator runtime{};
};

template <std::size_t N>
wfrac_protocol::MutableByteView view(std::array<uint8_t, N>& bytes) {
  return {bytes.data(), bytes.size()};
}

}  // namespace

// Rooted only by the smoke target's linker option. No startup call, task,
// registration, or global owner. This is a link witness, never executed.
extern "C" __attribute__((noinline)) int wfrac_profiled_runtime_link_witness() {
  ProfiledSmokeOwner owner;
  const wfrac_client::BindingEndpoint binding_endpoint{"compile-only.invalid", 51443U};
  // Taking the address retains the actual inline public initializer as well.
  auto volatile initialize = &wfrac_client::ProfiledDeviceBinding::initialize;
  const bool bound = (owner.binding.*initialize)(binding_endpoint, "synthetic-device", "synthetic-client",
                                                view(owner.aircon), view(owner.mac));
  const wfrac_client::ProfiledRuntimeBindings bindings{
      &owner.binding, &owner.time, &owner.clock, {binding_endpoint.host, binding_endpoint.port, 1000U},
      &owner.scheme, &owner.transport, &owner.state,
      {view(owner.request), {owner.response.data(), owner.response.size()},
       {view(owner.status_id), view(owner.base64), view(owner.raw), view(owner.firm),
        view(owner.wireless), view(owner.mcu)}}, view(owner.control)};
  const wfrac_client::RuntimePolicy policy{1000U, 100U, 100U, 100U, 5000U, 1000U, 2U, 2U, 2U, 4U};
  const auto initialized = owner.runtime.initialize_profiled(bindings, policy);
  const auto queued = owner.runtime.enqueue(wfrac_device_model::CommandIntent{});
  const auto step = owner.runtime.step();
  // An error takes precedence over the outcome, including clock regression.
  if (step.error != wfrac_client::RuntimeError::none) return static_cast<int>(step.error);
  return static_cast<int>(initialized) + static_cast<int>(queued) + (bound ? 0 : 1)
         + static_cast<int>(step.outcome);
}

// Compile/link coverage only; never called by app_main.
wfrac_device_model::ObservationMappingError extended_observation_link_smoke(
    const wfrac_protocol::AirconFrameView& frame,
    wfrac_device_model::ExtendedHvacObservation* observation) {
  return wfrac_device_model::map_aircon_frame_extended_observation(frame, observation);
}
// Pure decoder compile/link coverage; never called by the inert app_main.
wfrac_protocol::OperationValueError operation_value_link_smoke() {
  wfrac_protocol::AmbientTemperature ambient{};
  wfrac_protocol::CurrentRunEnergy energy{};
  wfrac_protocol::InferredCompressorFrequency frequency{};
  wfrac_protocol::InferredOperatingCurrent current{};
  wfrac_protocol::InferredDischargeTemperature temperature{};
  wfrac_protocol::InferredIndoorCoilTemperature indoor_coil{};
  wfrac_protocol::EevNetworkValue eev{};
  wfrac_protocol::OutdoorCoilRawValue outdoor_coil{};
  wfrac_protocol::TdshRawValue tdsh{};
  wfrac_protocol::decode_inferred_compressor_frequency({0x11U, 0x10U, 0, 0}, &frequency);
  wfrac_protocol::decode_inferred_operating_current({0x90U, 0x10U, 4U, 0}, &current);
  wfrac_protocol::decode_inferred_discharge_temperature({0x85U, 0x10U, 0x12U, 0}, &temperature);
  wfrac_protocol::decode_inferred_indoor_coil_temperature({0x81U, 0x20U, 170U, 0xA5U}, &indoor_coil);
  wfrac_protocol::decode_eev_network_value({0x13U, 0xA7U, 102U, 0x5CU}, &eev);
  wfrac_protocol::decode_outdoor_coil_raw_value({0x82U, 0xA5U, 0U, 0x5AU}, &outdoor_coil);
  wfrac_protocol::decode_tdsh_raw_value({0xB1U, 0xA5U, 0U, 0x5AU}, &tdsh);
  wfrac_protocol::decode_ambient_temperature({0x80U, 0x10U, 128U, 0}, &ambient);
  return wfrac_protocol::decode_current_run_energy({0x94U, 0x10U, 1U, 0}, &energy);
}

// Compile/link coverage only: never called by app_main; no protocol/runtime action.
wfrac_protocol::EncodeError vertical_vane_protocol_link_smoke() {
  wfrac_protocol::CommandState command{};
  const auto error = wfrac_protocol::encode_set_vertical_vane(
      wfrac_protocol::VerticalVaneCommand::position4, &command);
  const auto receive = wfrac_protocol::decode_vertical_direction(0x40U, 0x30U);
  return error == wfrac_protocol::EncodeError::none &&
                 receive.swing == wfrac_protocol::VerticalSwingState::swinging
             ? error
             : wfrac_protocol::EncodeError::invalid_vertical_vane;
}
