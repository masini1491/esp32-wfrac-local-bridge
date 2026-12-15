#include "wfrac_client/control_verification.hpp"

#include <cstring>

namespace wfrac_client {
namespace {

bool is_nonempty(const char* value) { return value != nullptr && value[0] != '\0'; }

bool is_valid_buffer(wfrac_protocol::MutableByteView buffer) {
  return buffer.data != nullptr && buffer.size != 0U;
}

bool is_valid_buffer(wfrac_transport::MutableByteView buffer) {
  return buffer.data != nullptr && buffer.size != 0U;
}

bool response_identity_matches(const wfrac_api::GetAirconStatContents& contents,
                               wfrac_protocol::MutableByteView identity_buffer,
                               const char* requested_aircon_id) {
  if (!contents.has_aircon_id) return true;
  const std::size_t requested_size = std::strlen(requested_aircon_id);
  return contents.aircon_id_size == requested_size &&
         std::memcmp(identity_buffer.data, requested_aircon_id, requested_size) == 0;
}

bool is_valid_common_input(const wfrac_api::ApiClientContext& context, const char* aircon_id,
                           wfrac_api::ITimeProvider* time_provider, const ClientEndpoint& endpoint,
                           wfrac_transport::SchemeCache* scheme_cache,
                           wfrac_transport::ITransport* transport,
                           const PostWriteVerificationBuffers& buffers,
                           wfrac_device_model::DeviceState* state,
                           PostWriteVerificationSession* session,
                           ControlVerificationReport* report) {
  return is_nonempty(context.api_version) && is_nonempty(context.device_id) &&
         is_nonempty(context.operator_id) && is_nonempty(aircon_id) && time_provider != nullptr &&
         is_nonempty(endpoint.host) && endpoint.port != 0U && endpoint.timeout_ms != 0U &&
         scheme_cache != nullptr && transport != nullptr && is_valid_buffer(buffers.request_buffer) &&
         is_valid_buffer(buffers.response_buffer) && is_valid_buffer(buffers.base64_scratch) &&
         is_valid_buffer(buffers.raw_aircon_stat) && state != nullptr && session != nullptr && report != nullptr;
}

void reset_report(ControlVerificationReport* report) {
  if (report != nullptr) *report = {};
}

void finish(wfrac_device_model::PendingCommandOutcome outcome, wfrac_device_model::DeviceState* state) {
  (void)wfrac_device_model::finish_pending_command(outcome, state);
}

ControlVerificationOutcome transport_failure(wfrac_transport::TransportError error,
                                             bool is_write,
                                             wfrac_device_model::DeviceState* state,
                                             ControlVerificationReport* report) {
  report->transport_error = error;
  const auto pending_outcome = error == wfrac_transport::TransportError::timeout
                                   ? wfrac_device_model::PendingCommandOutcome::timed_out
                                   : wfrac_device_model::PendingCommandOutcome::failed;
  finish(pending_outcome, state);
  report->outcome = is_write ? ControlVerificationOutcome::write_transport_failure
                             : ControlVerificationOutcome::readback_transport_failure;
  return report->outcome;
}

}  // namespace

ControlVerificationOutcome begin_set_aircon_stat_verification(
    const wfrac_device_model::CommandIntent& intent, wfrac_protocol::ByteView raw_aircon_stat,
    const wfrac_api::ApiClientContext& api_context, const char* aircon_id,
    wfrac_api::ITimeProvider* time_provider, const ClientEndpoint& endpoint,
    wfrac_transport::SchemeCache* scheme_cache, wfrac_transport::ITransport* transport,
    PostWriteVerificationPolicy policy, PostWriteVerificationBuffers buffers,
    wfrac_device_model::DeviceState* state, PostWriteVerificationSession* session,
    ControlVerificationReport* report) {
  reset_report(report);
  if (!is_valid_common_input(api_context, aircon_id, time_provider, endpoint, scheme_cache, transport, buffers,
                             state, session, report) ||
      raw_aircon_stat.data == nullptr || raw_aircon_stat.size == 0U || policy.max_readback_attempts == 0U) {
    if (report != nullptr) report->outcome = ControlVerificationOutcome::invalid_argument;
    return ControlVerificationOutcome::invalid_argument;
  }
  if (wfrac_device_model::begin_pending_command(intent, state) != wfrac_device_model::DeviceStateError::none) {
    report->outcome = ControlVerificationOutcome::state_error;
    return report->outcome;
  }
  // Initialize only after acquiring the pending command; busy rejection must
  // preserve the existing caller-scheduled verification session.
  *session = {};
  if (wfrac_device_model::stage_desired_intent(intent, state) != wfrac_device_model::DeviceStateError::none) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    report->outcome = ControlVerificationOutcome::state_error;
    return report->outcome;
  }

  wfrac_api::ApiRequestView write_request{};
  if (wfrac_api::build_set_aircon_stat_request(api_context, aircon_id, raw_aircon_stat, time_provider,
                                               buffers.request_buffer, &write_request) !=
      wfrac_api::ApiRequestError::none) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    report->outcome = ControlVerificationOutcome::write_request_failure;
    return report->outcome;
  }

  wfrac_transport::TransportResponse response{};
  const auto transport_error = execute_api_request(write_request, endpoint, scheme_cache, transport,
                                                    buffers.response_buffer, &response);
  if (transport_error != wfrac_transport::TransportError::none) {
    return transport_failure(transport_error, true, state, report);
  }

  wfrac_api::ApiResponseEnvelopeView envelope{};
  report->response_error = wfrac_api::parse_api_response_envelope(
      {buffers.response_buffer.data, response.body_size}, "setAirconStat", &envelope);
  if (report->response_error != wfrac_api::ApiResponseError::none) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    report->outcome = ControlVerificationOutcome::write_response_failure;
    return report->outcome;
  }
  report->application_result = envelope.result;
  if (envelope.result != 0) {
    finish(wfrac_device_model::PendingCommandOutcome::rejected, state);
    report->outcome = ControlVerificationOutcome::write_rejected;
    return report->outcome;
  }

  if (wfrac_device_model::mark_pending_command_accepted(state) != wfrac_device_model::DeviceStateError::none ||
      wfrac_device_model::begin_pending_verification(state) != wfrac_device_model::DeviceStateError::none) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    report->outcome = ControlVerificationOutcome::state_error;
    return report->outcome;
  }
  session->write_accepted = true;
  session->max_readback_attempts = policy.max_readback_attempts;
  report->outcome = ControlVerificationOutcome::accepted;
  return report->outcome;
}

ControlVerificationOutcome perform_post_write_readback(
    const wfrac_api::ApiClientContext& api_context, const char* aircon_id,
    wfrac_api::ITimeProvider* time_provider, const ClientEndpoint& endpoint,
    wfrac_transport::SchemeCache* scheme_cache, wfrac_transport::ITransport* transport,
    PostWriteVerificationBuffers buffers, wfrac_device_model::DeviceState* state,
    PostWriteVerificationSession* session, ControlVerificationReport* report) {
  reset_report(report);
  if (!is_valid_common_input(api_context, aircon_id, time_provider, endpoint, scheme_cache, transport, buffers,
                             state, session, report) ||
      !session->write_accepted || session->max_readback_attempts == 0U ||
      session->readback_attempts >= session->max_readback_attempts || !state->pending.intent.has_value() ||
      state->pending.phase != wfrac_device_model::PendingCommandPhase::verifying) {
    if (report != nullptr) report->outcome = ControlVerificationOutcome::invalid_argument;
    return ControlVerificationOutcome::invalid_argument;
  }

  wfrac_api::ApiRequestView read_request{};
  if (wfrac_api::build_get_aircon_stat_request(api_context, aircon_id, time_provider, buffers.request_buffer,
                                               &read_request) != wfrac_api::ApiRequestError::none) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    report->outcome = ControlVerificationOutcome::readback_request_failure;
    return report->outcome;
  }
  ++session->readback_attempts;

  wfrac_transport::TransportResponse response{};
  const auto transport_error = execute_api_request(read_request, endpoint, scheme_cache, transport,
                                                    buffers.response_buffer, &response);
  if (transport_error != wfrac_transport::TransportError::none) {
    return transport_failure(transport_error, false, state, report);
  }

  wfrac_api::ApiResponseEnvelopeView envelope{};
  report->response_error = wfrac_api::parse_api_response_envelope(
      {buffers.response_buffer.data, response.body_size}, "getAirconStat", &envelope);
  if (report->response_error != wfrac_api::ApiResponseError::none || envelope.result != 0 ||
      !envelope.has_contents) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    session->write_accepted = false;
    report->application_result = envelope.result;
    report->outcome = ControlVerificationOutcome::readback_response_failure;
    return report->outcome;
  }
  report->application_result = envelope.result;

  wfrac_api::GetAirconStatContents contents{};
  report->response_error = wfrac_api::parse_get_aircon_stat_contents(
      envelope.contents_json, buffers.request_buffer, buffers.base64_scratch, buffers.raw_aircon_stat, &contents);
  if (report->response_error != wfrac_api::ApiResponseError::none) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    session->write_accepted = false;
    report->outcome = ControlVerificationOutcome::readback_response_failure;
    return report->outcome;
  }
  if (!response_identity_matches(contents, buffers.request_buffer, aircon_id)) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    session->write_accepted = false;
    report->outcome = ControlVerificationOutcome::readback_identity_mismatch;
    return report->outcome;
  }

  const auto reconciled = wfrac_device_model::reconcile_aircon_frame_observation(contents.frame, state);
  report->observation_error = reconciled.error;
  if (reconciled.error != wfrac_device_model::ObservationMappingError::none) {
    finish(wfrac_device_model::PendingCommandOutcome::failed, state);
    report->outcome = ControlVerificationOutcome::readback_observation_failure;
    return report->outcome;
  }
  report->validated_raw_aircon_stat_size = contents.raw_aircon_stat_size;
  if (reconciled.reconciliation.pending == wfrac_device_model::PendingReconciliation::observed_converged) {
    session->write_accepted = false;
    report->outcome = ControlVerificationOutcome::confirmed;
    return report->outcome;
  }

  session->conflicting_observation_seen = true;
  if (session->readback_attempts == session->max_readback_attempts) {
    finish(wfrac_device_model::PendingCommandOutcome::not_confirmed, state);
    session->write_accepted = false;
    report->outcome = ControlVerificationOutcome::not_confirmed;
    return report->outcome;
  }
  report->outcome = ControlVerificationOutcome::verifying;
  return report->outcome;
}

namespace {
using Outcome = ControlVerificationOutcome;
using PendingOutcome = wfrac_device_model::PendingCommandOutcome;

bool confirmed(wfrac_transport::SchemeKnowledge knowledge) {
  using Knowledge = wfrac_transport::SchemeKnowledge;
  return knowledge == Knowledge::http_confirmed || knowledge == Knowledge::https_confirmed;
}

bool valid_profiled_call(wfrac_api::ITimeProvider* time, const ClientEndpoint& endpoint,
                         ProfiledVerificationBuffers buffers) {
  return time && is_nonempty(endpoint.host) && endpoint.port && endpoint.timeout_ms &&
         is_valid_buffer(buffers.request) && is_valid_buffer(buffers.response);
}
}  // namespace

ControlVerificationOutcome begin_profiled_set_aircon_stat_verification(
    const wfrac_device_model::CommandIntent& intent, wfrac_protocol::ByteView raw,
    ProfiledDeviceBinding& binding, wfrac_api::ITimeProvider* time, const ClientEndpoint& endpoint,
    wfrac_transport::SchemeCache& cache, wfrac_transport::ITransport& transport,
    PostWriteVerificationPolicy policy, ProfiledVerificationBuffers buffers,
    wfrac_device_model::DeviceState& state, ProfiledVerificationSession& session,
    ProfiledVerificationReport& report) {
  report = {};
  if (!valid_profiled_call(time, endpoint, buffers) || !policy.max_readback_attempts || !raw.data || !raw.size)
    return report.outcome;
  const BindingEndpoint target{endpoint.host, endpoint.port};
  report.error = binding.admit_write(target);
  if (report.error != BindingError::none || !confirmed(cache.knowledge)) return report.outcome;
  if (session.binding ||
      wfrac_device_model::begin_pending_command(intent, &state) != wfrac_device_model::DeviceStateError::none)
    return report.outcome = Outcome::state_error;
  const auto terminal = [&](Outcome outcome, PendingOutcome pending) {
    finish(pending, &state);
    return report.outcome = outcome;
  };
  if (wfrac_device_model::stage_desired_intent(intent, &state) != wfrac_device_model::DeviceStateError::none)
    return terminal(Outcome::state_error, PendingOutcome::failed);
  wfrac_api::ApiRequestView request{};
  report.error = binding.build_set(target, raw, time, buffers.request, &request);
  if (report.error != BindingError::none)
    return terminal(Outcome::write_request_failure, PendingOutcome::failed);
  const auto scheme = cache.knowledge;
  const auto generation = binding.identity_generation();
  binding.invalidate_profile();
  wfrac_transport::TransportResponse response{};
  report.transport_error = execute_api_request(request, endpoint, &cache, &transport, buffers.response, &response);
  if (report.transport_error != wfrac_transport::TransportError::none)
    return terminal(Outcome::write_transport_failure,
                    report.transport_error == wfrac_transport::TransportError::timeout ? PendingOutcome::timed_out
                                                                                     : PendingOutcome::failed);
  wfrac_api::ApiResponseEnvelopeView envelope{};
  if (response.http_status != 200) report.error = BindingError::http;
  else if (response.body_size > buffers.response.size) report.error = BindingError::capacity;
  else if (wfrac_api::parse_api_response_envelope({buffers.response.data, response.body_size},
                                                 "setAirconStat", &envelope) != wfrac_api::ApiResponseError::none)
    report.error = BindingError::envelope;
  if (report.error != BindingError::none) return terminal(Outcome::write_response_failure, PendingOutcome::failed);
  if (envelope.result != 0) {
    report.error = BindingError::result;
    return terminal(Outcome::write_rejected, PendingOutcome::rejected);
  }
  if (wfrac_device_model::mark_pending_command_accepted(&state) != wfrac_device_model::DeviceStateError::none ||
      wfrac_device_model::begin_pending_verification(&state) != wfrac_device_model::DeviceStateError::none)
    return terminal(Outcome::state_error, PendingOutcome::failed);
  session = {&binding, &state, &cache, target, generation, scheme, 0U, policy.max_readback_attempts};
  return report.outcome = Outcome::accepted;
}

ControlVerificationOutcome perform_profiled_post_write_readback(
    ProfiledDeviceBinding& binding, wfrac_api::ITimeProvider* time, const ClientEndpoint& endpoint,
    wfrac_transport::SchemeCache& cache, wfrac_transport::ITransport& transport,
    ProfiledVerificationBuffers buffers, wfrac_device_model::DeviceState& state,
    ProfiledVerificationSession& session, ProfiledVerificationReport& report) {
  report = {};
  if (session.binding != &binding || session.state != &state || session.cache != &cache ||
      !endpoint.host || endpoint.port != session.endpoint.port ||
      std::strcmp(endpoint.host, session.endpoint.host) != 0) return report.outcome;
  const auto terminal = [&](Outcome outcome, PendingOutcome pending) {
    finish(pending, &state);
    session.binding = nullptr;
    return report.outcome = outcome;
  };
  if (binding.identity_generation() != session.generation || cache.knowledge != session.scheme ||
      !confirmed(cache.knowledge)) return terminal(Outcome::state_error, PendingOutcome::failed);
  if (!valid_profiled_call(time, endpoint, buffers) || !state.pending.intent.has_value() ||
      state.pending.phase != wfrac_device_model::PendingCommandPhase::verifying ||
      session.attempts >= session.limit) return terminal(Outcome::state_error, PendingOutcome::failed);
  const BindingEndpoint target{endpoint.host, endpoint.port};
  wfrac_api::ApiRequestView request{};
  report.error = binding.build_status(target, time, buffers.request, &request);
  if (report.error != BindingError::none)
    return terminal(Outcome::readback_request_failure, PendingOutcome::failed);
  ++session.attempts;
  wfrac_transport::TransportResponse response{};
  report.transport_error = execute_api_request(request, endpoint, &cache, &transport, buffers.response, &response);
  wfrac_api::GetAirconStatContents parsed{};
  report.error = binding.adopt_status(target, report.transport_error, response.http_status,
      {buffers.response.data, response.body_size}, buffers.response.size, buffers.scratch, &parsed);
  if (report.transport_error != wfrac_transport::TransportError::none)
    return terminal(Outcome::readback_transport_failure,
                    report.transport_error == wfrac_transport::TransportError::timeout ? PendingOutcome::timed_out
                                                                                     : PendingOutcome::failed);
  if (report.error != BindingError::none)
    return terminal(report.error == BindingError::identity ? Outcome::readback_identity_mismatch
                                                          : Outcome::readback_response_failure, PendingOutcome::failed);
  const auto observation = wfrac_device_model::reconcile_aircon_frame_observation(parsed.frame, &state);
  if (observation.error != wfrac_device_model::ObservationMappingError::none) {
    binding.invalidate_profile();
    return terminal(Outcome::readback_observation_failure, PendingOutcome::failed);
  }
  report.validated_raw_size = parsed.raw_aircon_stat_size;
  if (observation.reconciliation.pending == wfrac_device_model::PendingReconciliation::observed_converged) {
    session.binding = nullptr;
    return report.outcome = Outcome::confirmed;
  }
  if (session.attempts == session.limit) return terminal(Outcome::not_confirmed, PendingOutcome::not_confirmed);
  return report.outcome = Outcome::verifying;
}

}  // namespace wfrac_client
