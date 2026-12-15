#include "wfrac_client/runtime_orchestrator.hpp"

#include <cstring>
#include <limits>

namespace wfrac_client {
namespace {

bool nonempty(const char* value) { return value != nullptr && value[0] != '\0'; }
bool response_identity_matches(const wfrac_api::GetAirconStatContents& contents,
                               wfrac_protocol::MutableByteView identity_buffer,
                               const char* requested_aircon_id) {
  if (!contents.has_aircon_id) return true;
  const std::size_t requested_size = std::strlen(requested_aircon_id);
  return contents.aircon_id_size == requested_size &&
         std::memcmp(identity_buffer.data, requested_aircon_id, requested_size) == 0;
}
uint64_t after(uint64_t now, uint64_t delay) {
  return delay > std::numeric_limits<uint64_t>::max() - now
             ? std::numeric_limits<uint64_t>::max() : now + delay;
}
bool transient_read_error(wfrac_transport::TransportError error) {
  using E = wfrac_transport::TransportError;
  return error == E::timeout || error == E::connection_failure || error == E::io_failure;
}
template <std::size_t N>
bool valid_buffers(const wfrac_protocol::MutableByteView (&buffers)[N]) {
  for (std::size_t i = 0; i < N; ++i) {
    if (buffers[i].data == nullptr || buffers[i].size == 0U) return false;
    const auto start = reinterpret_cast<uintptr_t>(buffers[i].data);
    if (buffers[i].size > std::numeric_limits<uintptr_t>::max() - start) return false;
    for (std::size_t j = 0; j < i; ++j) {
      const auto other = reinterpret_cast<uintptr_t>(buffers[j].data);
      if (start < other + buffers[j].size && other < start + buffers[i].size) return false;
    }
  }
  return true;
}

bool valid_policy(const RuntimePolicy& p) {
  return p.poll_interval_ms && p.poll_retry_interval_ms && p.readback_interval_ms &&
         p.command_deadline_ms && p.max_baseline_age_ms && p.max_poll_attempts &&
         p.max_readback_attempts && p.availability_failure_threshold && p.queue_capacity &&
         p.queue_capacity <= RuntimeOrchestrator::max_queue_capacity;
}

using Knowledge = wfrac_transport::SchemeKnowledge;
using Phase = wfrac_device_model::PendingCommandPhase;
using PendingOutcome = wfrac_device_model::PendingCommandOutcome;
using Verification = ControlVerificationOutcome;

bool confirmed(Knowledge scheme) {
  return scheme == Knowledge::http_confirmed || scheme == Knowledge::https_confirmed;
}

bool matches_intent(const wfrac_device_model::CommandIntent& a,
                    const wfrac_device_model::CommandIntent& b) {
  return std::visit([&b](const auto& intent) {
    const auto* other = std::get_if<std::decay_t<decltype(intent)>>(&b);
    return other && other->value == intent.value;
  }, a);
}

}  // namespace

RuntimeError RuntimeOrchestrator::initialize(RuntimeBindings b, RuntimePolicy p) {
  if (initialized_ || executing_) return RuntimeError::busy;
  const wfrac_protocol::MutableByteView buffers[] = {
      b.buffers.request_buffer, {b.buffers.response_buffer.data, b.buffers.response_buffer.size},
      b.buffers.base64_scratch, b.buffers.raw_aircon_stat, b.control_raw};
  if (!nonempty(b.api_context.api_version) || !nonempty(b.api_context.device_id) ||
      !nonempty(b.api_context.operator_id) || !nonempty(b.aircon_id) || b.time_provider == nullptr ||
      b.clock == nullptr || !nonempty(b.endpoint.host) || b.endpoint.port == 0 ||
      b.endpoint.timeout_ms == 0 || b.scheme_cache == nullptr || b.transport == nullptr ||
      b.state == nullptr || !valid_buffers(buffers) || !valid_policy(p)) return RuntimeError::invalid_argument;
  if (b.state->pending.intent.has_value() || b.state->pending.phase !=
      wfrac_device_model::PendingCommandPhase::none) return RuntimeError::state_conflict;
  bindings_ = b;
  policy_ = p;
  last_now_ = b.clock->now_ms();
  next_poll_ = last_now_;
  initialized_ = true;
  return RuntimeError::none;
}

RuntimeError RuntimeOrchestrator::initialize_profiled(ProfiledRuntimeBindings b, RuntimePolicy p) {
  if (initialized_ || executing_) return RuntimeError::busy;
  const auto& scratch = b.buffers.scratch;
  const wfrac_protocol::MutableByteView buffers[] = {
      b.buffers.request, {b.buffers.response.data, b.buffers.response.size}, scratch.status_id,
      scratch.base64, scratch.raw, scratch.firm, scratch.wireless, scratch.mcu, b.control_raw};
  if (!b.binding || b.binding->identity_generation() == 0 || b.binding->bootstrapped() ||
      !b.time_provider || !b.clock || !nonempty(b.endpoint.host) || !b.endpoint.port ||
      !b.endpoint.timeout_ms || !b.scheme_cache || !b.transport || !b.state ||
      !valid_buffers(buffers) || !valid_policy(p) ||
      (b.scheme_cache->knowledge != Knowledge::unknown && !confirmed(b.scheme_cache->knowledge)))
    return RuntimeError::invalid_argument;
  const auto& desired = b.state->desired;
  if (b.state->pending.intent || b.state->pending.phase != Phase::none || b.state->observed.has_value ||
      desired.power || desired.mode || desired.fan || desired.target_temperature_centi_celsius ||
      b.state->availability != wfrac_device_model::AvailabilityState::unknown)
    return RuntimeError::state_conflict;

  bindings_.time_provider = b.time_provider;
  bindings_.clock = b.clock;
  bindings_.endpoint = b.endpoint;
  bindings_.scheme_cache = b.scheme_cache;
  bindings_.transport = b.transport;
  bindings_.state = b.state;
  bindings_.control_raw = b.control_raw;
  profile_binding_ = b.binding;
  profiled_buffers_ = b.buffers;
  policy_ = p;
  generation_ = b.binding->identity_generation();
  scheme_ = b.scheme_cache->knowledge;
  initialized_ = true;
  return RuntimeError::none;
}

RuntimeError RuntimeOrchestrator::enqueue(const wfrac_device_model::CommandIntent& intent) {
  if (!initialized_) return RuntimeError::invalid_argument;
  if (executing_) return RuntimeError::busy;
  if (profile_binding_) {
    const auto lifecycle = check_profiled_lifecycle();
    if (lifecycle != RuntimeError::none) return lifecycle;
    if (!bootstrap_complete_) return RuntimeError::bootstrap_required;
  }
  // Validate using the existing semantic mapper, without mutating desired on error.
  wfrac_protocol::CommandState command{};
  if (wfrac_device_model::map_command_intent_to_protocol(intent, &command) !=
      wfrac_device_model::ProtocolCommandMappingError::none) return RuntimeError::invalid_argument;
  std::size_t slot = queued_;
  for (std::size_t i = 0; i < queued_; ++i) {
    if (queue_[i].index() == intent.index()) { slot = i; break; }
  }
  if (slot == queued_ && queued_ == policy_.queue_capacity) return RuntimeError::queue_full;
  if (wfrac_device_model::stage_desired_intent(intent, bindings_.state) !=
      wfrac_device_model::DeviceStateError::none) return RuntimeError::invalid_argument;
  queue_[slot] = intent;
  if (slot == queued_) ++queued_;
  return RuntimeError::none;
}

void RuntimeOrchestrator::pop() {
  for (std::size_t i = 1; i < queued_; ++i) queue_[i - 1] = queue_[i];
  --queued_;
}

bool RuntimeOrchestrator::desired_present(const wfrac_device_model::CommandIntent& intent) const {
  const auto& desired = bindings_.state->desired;
  return std::visit([&desired](const auto& value) {
    using T = std::decay_t<decltype(value)>;
    if constexpr (std::is_same_v<T, wfrac_device_model::SetPowerIntent>) return desired.power.has_value();
    else if constexpr (std::is_same_v<T, wfrac_device_model::SetModeIntent>) return desired.mode.has_value();
    else if constexpr (std::is_same_v<T, wfrac_device_model::SetFanIntent>) return desired.fan.has_value();
    else return desired.target_temperature_centi_celsius.has_value();
  }, intent);
}

void RuntimeOrchestrator::record_read(bool success) {
  if (success) {
    read_failures_ = 0;
    wfrac_device_model::set_availability(wfrac_device_model::AvailabilityState::available, bindings_.state);
  } else {
    if (read_failures_ < policy_.availability_failure_threshold) ++read_failures_;
    if (read_failures_ == policy_.availability_failure_threshold)
      wfrac_device_model::set_availability(wfrac_device_model::AvailabilityState::unavailable, bindings_.state);
  }
}

void RuntimeOrchestrator::poll(RuntimeStepReport* r) {
  r->action = RuntimeAction::poll;
  r->outcome = RuntimeOutcome::failed;
  baseline_size_ = 0;  // The parser may overwrite raw storage even on failure.
  wfrac_api::ApiRequestView request{};
  r->request_error = wfrac_api::build_get_aircon_stat_request(
      bindings_.api_context, bindings_.aircon_id, bindings_.time_provider,
      bindings_.buffers.request_buffer, &request);
  if (r->request_error != wfrac_api::ApiRequestError::none) return;
  ++poll_attempts_;
  wfrac_transport::TransportResponse response{};
  r->transport_error = execute_api_request(request, bindings_.endpoint, bindings_.scheme_cache,
      bindings_.transport, bindings_.buffers.response_buffer, &response);
  if (r->transport_error != wfrac_transport::TransportError::none) {
    record_read(false);
    r->poll_retry_scheduled = transient_read_error(r->transport_error) &&
                             poll_attempts_ < policy_.max_poll_attempts;
    return;
  }
  wfrac_api::ApiResponseEnvelopeView envelope{};
  r->response_error = wfrac_api::parse_api_response_envelope(
      {bindings_.buffers.response_buffer.data, response.body_size}, "getAirconStat", &envelope);
  if (r->response_error != wfrac_api::ApiResponseError::none || envelope.result != 0 || !envelope.has_contents) {
    record_read(false);
    return;
  }
  wfrac_api::GetAirconStatContents contents{};
  r->response_error = wfrac_api::parse_get_aircon_stat_contents(envelope.contents_json,
      bindings_.buffers.request_buffer,
      bindings_.buffers.base64_scratch, bindings_.buffers.raw_aircon_stat, &contents);
  if (r->response_error != wfrac_api::ApiResponseError::none) { record_read(false); return; }
  if (!response_identity_matches(contents, bindings_.buffers.request_buffer, bindings_.aircon_id)) {
    r->error = RuntimeError::response_identity_mismatch;
    record_read(false);
    return;
  }
  r->observation_error = wfrac_device_model::reconcile_aircon_frame_observation(contents.frame, bindings_.state).error;
  if (r->observation_error != wfrac_device_model::ObservationMappingError::none) { record_read(false); return; }
  baseline_size_ = contents.raw_aircon_stat_size;
  record_read(true);
  r->outcome = RuntimeOutcome::observation;
}

void RuntimeOrchestrator::finish_verification(PendingOutcome outcome) {
  if (!profile_binding_ || (profiled_session_.binding && bindings_.state->pending.intent &&
      bindings_.state->pending.phase == Phase::verifying &&
      matches_intent(*bindings_.state->pending.intent, active_intent_))) {
    (void)wfrac_device_model::finish_pending_command(outcome, bindings_.state);
  }
  session_ = {};
  profiled_session_ = {};
}

void RuntimeOrchestrator::retire_profiled(bool owns_state) {
  lifecycle_fault_ = true;
  baseline_size_ = 0;
  queued_ = 0;
  if (profile_binding_->identity_generation() == generation_) profile_binding_->invalidate_profile();
  if (owns_state) {
    finish_verification(PendingOutcome::failed);
    bindings_.state->observed = {};
    wfrac_device_model::clear_all_desired(bindings_.state);
    bindings_.state->availability = wfrac_device_model::AvailabilityState::unknown;
  } else {
    profiled_session_ = {};
  }
}

RuntimeError RuntimeOrchestrator::check_profiled_lifecycle() {
  if (lifecycle_fault_) return RuntimeError::profiled_lifecycle_fault;
  const auto& pending = bindings_.state->pending;
  const bool owns_state = verifying()
      ? pending.intent && pending.phase == Phase::verifying && matches_intent(*pending.intent, active_intent_)
      : !pending.intent && pending.phase == Phase::none;
  if (!owns_state) {
    retire_profiled(false);
    return RuntimeError::state_conflict;
  }
  if (profile_binding_->identity_generation() != generation_ ||
      bindings_.scheme_cache->knowledge != scheme_) {
    retire_profiled(true);
    return RuntimeError::profiled_lifecycle_fault;
  }
  return RuntimeError::none;
}

void RuntimeOrchestrator::profiled_read(bool bootstrap, RuntimeStepReport& r) {
  r.action = bootstrap ? RuntimeAction::bootstrap : RuntimeAction::poll;
  r.outcome = RuntimeOutcome::failed;
  baseline_size_ = 0;
  const BindingEndpoint endpoint{bindings_.endpoint.host, bindings_.endpoint.port};
  auto& binding = *profile_binding_;
  const auto& buffers = profiled_buffers_;
  wfrac_api::ApiRequestView request{};
  r.binding_error = bootstrap
      ? binding.build_device_info(endpoint, bindings_.time_provider, buffers.request, &request)
      : binding.build_status(endpoint, bindings_.time_provider, buffers.request, &request);
  if (r.binding_error != BindingError::none) {
    if (bootstrap) {
      retire_profiled(true);
      r.error = RuntimeError::profiled_lifecycle_fault;
    } else {
      binding.invalidate_profile();
    }
    return;
  }
  if (!bootstrap) ++poll_attempts_;
  wfrac_transport::TransportResponse response{};
  r.transport_error = execute_api_request(request, bindings_.endpoint, bindings_.scheme_cache,
      bindings_.transport, buffers.response, &response);
  const wfrac_protocol::ByteView body{buffers.response.data, response.body_size};
  if (bootstrap) {
    r.binding_error = binding.adopt_bootstrap(endpoint, r.transport_error, response.http_status,
                                              body, buffers.response.size);
    if (r.binding_error != BindingError::none || !confirmed(bindings_.scheme_cache->knowledge)) {
      retire_profiled(true);
      r.error = RuntimeError::profiled_lifecycle_fault;
      return;
    }
    generation_ = binding.identity_generation();
    scheme_ = bindings_.scheme_cache->knowledge;
    bootstrap_complete_ = true;
    r.outcome = RuntimeOutcome::accepted;
    return;
  }

  wfrac_api::GetAirconStatContents contents{};
  r.binding_error = binding.adopt_status(endpoint, r.transport_error, response.http_status,
      body, buffers.response.size, buffers.scratch, &contents);
  if (binding.identity_generation() != generation_) {
    retire_profiled(true);
    r.error = RuntimeError::profiled_lifecycle_fault;
    return;
  }
  if (r.binding_error != BindingError::none) {
    record_read(false);
    r.poll_retry_scheduled = transient_read_error(r.transport_error) && poll_attempts_ < policy_.max_poll_attempts;
    return;
  }
  r.observation_error =
      wfrac_device_model::reconcile_aircon_frame_observation(contents.frame, bindings_.state).error;
  if (r.observation_error != wfrac_device_model::ObservationMappingError::none) {
    binding.invalidate_profile();
    record_read(false);
    return;
  }
  baseline_size_ = contents.raw_aircon_stat_size;
  record_read(true);
  r.outcome = RuntimeOutcome::observation;
}

void RuntimeOrchestrator::readback(RuntimeStepReport& r) {
  r.action = RuntimeAction::readback;
  baseline_size_ = 0;
  Verification outcome;
  if (profile_binding_) {
    auto& evidence = r.profiled_verification;
    outcome = perform_profiled_post_write_readback(*profile_binding_, bindings_.time_provider,
        bindings_.endpoint, *bindings_.scheme_cache, *bindings_.transport, profiled_buffers_,
        *bindings_.state, profiled_session_, evidence);
    r.binding_error = evidence.error;
    r.transport_error = evidence.transport_error;
    if (profile_binding_->identity_generation() != generation_) {
      retire_profiled(true);
      r.error = RuntimeError::profiled_lifecycle_fault;
      r.outcome = RuntimeOutcome::failed;
      return;
    }
    baseline_size_ = evidence.validated_raw_size;
    if (outcome == Verification::readback_request_failure) profile_binding_->invalidate_profile();
  } else {
    outcome = perform_post_write_readback(bindings_.api_context, bindings_.aircon_id,
        bindings_.time_provider, bindings_.endpoint, bindings_.scheme_cache, bindings_.transport,
        bindings_.buffers, bindings_.state, &session_, &r.verification);
    baseline_size_ = r.verification.validated_raw_aircon_stat_size;
  }
  if (baseline_size_) record_read(true);
  else if (outcome != Verification::readback_request_failure) record_read(false);
  r.outcome = outcome == Verification::confirmed ? RuntimeOutcome::confirmed :
              outcome == Verification::verifying ? RuntimeOutcome::verifying :
              outcome == Verification::not_confirmed ? RuntimeOutcome::not_confirmed :
              RuntimeOutcome::failed;
  if (outcome != Verification::verifying) {
    session_ = {};
    profiled_session_ = {};
  }
}

void RuntimeOrchestrator::write(uint64_t now, bool& operation_deadline, RuntimeStepReport& r) {
  r.action = RuntimeAction::write;
  r.outcome = RuntimeOutcome::failed;
  const auto storage = profile_binding_ ? profiled_buffers_.scratch.raw : bindings_.buffers.raw_aircon_stat;
  wfrac_protocol::AirconFrameView frame{};
  if (wfrac_protocol::parse_aircon_stat({storage.data, baseline_size_}, &frame) !=
      wfrac_protocol::FrameError::none || !frame.command.crc_valid || !frame.receive.crc_valid) {
    baseline_size_ = 0;
    if (profile_binding_) profile_binding_->invalidate_profile();
    else pop();  // Preserve legacy handling of invalid cached frames.
    r.mapping_error = wfrac_device_model::ProtocolRequestMappingError::invalid_receive_baseline;
    return;
  }
  const auto intent = queue_[0];
  pop();
  std::size_t size = 0;
  r.mapping_error = wfrac_device_model::build_control_aircon_stat(intent, frame.receive, bindings_.control_raw, &size);
  if (r.mapping_error != wfrac_device_model::ProtocolRequestMappingError::none) return;

  const wfrac_protocol::ByteView raw{bindings_.control_raw.data, size};
  operation_deadline = true;
  command_deadline_ = after(now, policy_.command_deadline_ms);
  Verification outcome;
  if (profile_binding_) {
    active_intent_ = intent;
    auto& evidence = r.profiled_verification;
    outcome = begin_profiled_set_aircon_stat_verification(intent, raw, *profile_binding_,
        bindings_.time_provider, bindings_.endpoint, *bindings_.scheme_cache, *bindings_.transport,
        {policy_.max_readback_attempts}, profiled_buffers_, *bindings_.state, profiled_session_, evidence);
    r.binding_error = evidence.error;
    r.transport_error = evidence.transport_error;
    if (profile_binding_->profile() == wfrac_api::AccountProfile::unknown) baseline_size_ = 0;
  } else {
    baseline_size_ = 0;
    outcome = begin_set_aircon_stat_verification(intent, raw, bindings_.api_context,
        bindings_.aircon_id, bindings_.time_provider, bindings_.endpoint, bindings_.scheme_cache,
        bindings_.transport, {policy_.max_readback_attempts}, bindings_.buffers, bindings_.state,
        &session_, &r.verification);
  }
  if (outcome == Verification::accepted) r.outcome = RuntimeOutcome::accepted;
}

RuntimeStepReport RuntimeOrchestrator::step() {
  RuntimeStepReport r{};
  if (!initialized_) { r.error = RuntimeError::invalid_argument; return r; }
  if (executing_) { r.error = RuntimeError::busy; return r; }
  if (profile_binding_) {
    r.error = check_profiled_lifecycle();
    if (r.error != RuntimeError::none) return r;
  }
  // Guard the profiled clock callback as well as time and transport callbacks.
  if (profile_binding_) executing_ = true;
  const auto now = bindings_.clock->now_ms();
  if (clock_fault_ || now < last_now_) {
    clock_fault_ = true;
    r.error = RuntimeError::clock_regressed;
    if (profile_binding_) {
      retire_profiled(true);
      executing_ = false;
    }
    return r;
  }
  last_now_ = now;
  if (!profile_binding_ &&
      (bindings_.state->pending.intent.has_value() != session_.write_accepted ||
       (session_.write_accepted && bindings_.state->pending.phase != Phase::verifying))) {
    r.error = RuntimeError::state_conflict;
    return r;
  }
  executing_ = true;
  bool operation_deadline = false;
  if (profile_binding_ && !bootstrap_complete_) {
    profiled_read(true, r);
  } else if (verifying()) {
    if (now >= command_deadline_) {
      r.action = RuntimeAction::expire_command;
      r.outcome = RuntimeOutcome::timed_out;
      finish_verification(PendingOutcome::timed_out);
    } else if (now >= next_readback_) {
      operation_deadline = true;
      readback(r);
    }
  } else if (queued_ != 0 && !desired_present(queue_[0])) {
    r.action = RuntimeAction::discard_satisfied;
    pop();
  } else {
    if (profile_binding_ && baseline_size_ && now - baseline_at_ > policy_.max_baseline_age_ms)
      baseline_size_ = 0;
    const bool fresh = baseline_size_ && now - baseline_at_ <= policy_.max_baseline_age_ms;
    if (queued_ != 0 && fresh && (!profile_binding_ ||
        profile_binding_->admit_write({bindings_.endpoint.host, bindings_.endpoint.port}) == BindingError::none)) {
      write(now, operation_deadline, r);
    } else if (now >= next_poll_) {
      if (profile_binding_) profiled_read(false, r);
      else poll(&r);
    }
  }
  const auto end = bindings_.clock->now_ms();
  if (end < now) {
    clock_fault_ = true;
    r.error = RuntimeError::clock_regressed;
    if (profile_binding_ && !lifecycle_fault_) {
      const auto lifecycle = check_profiled_lifecycle();
      if (lifecycle == RuntimeError::none) retire_profiled(true);
    }
  } else {
    last_now_ = end;
    if (baseline_size_ != 0 && (r.outcome == RuntimeOutcome::observation || r.action == RuntimeAction::readback))
      baseline_at_ = end;
    if (r.action == RuntimeAction::poll) {
      next_poll_ = after(end, r.poll_retry_scheduled ? policy_.poll_retry_interval_ms : policy_.poll_interval_ms);
      if (!r.poll_retry_scheduled) poll_attempts_ = 0;
    }
    if (r.action == RuntimeAction::readback || r.action == RuntimeAction::write) {
      next_readback_ = after(end, r.action == RuntimeAction::write ? policy_.verification_delay_ms : policy_.readback_interval_ms);
      next_poll_ = after(end, policy_.poll_interval_ms);
    }
    if (operation_deadline && end >= command_deadline_) {
      finish_verification(PendingOutcome::timed_out);
      r.outcome = RuntimeOutcome::timed_out;
    }
  }
  executing_ = false;
  return r;
}

}  // namespace wfrac_client
