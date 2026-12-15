#!/usr/bin/env python3
"""Validate the Phase 0 machine-readable WF-RAC contract.

Read-only, deterministic, dependency-free host-side validation. This script
does not access the network and does not implement any WF-RAC runtime.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[1]
CONTRACT = ROOT / "specs" / "wf-rac-contracts.json"
EVIDENCE_LEVELS = {
    "CONFIRMED_UPSTREAM",
    "CONFIRMED_LOCAL",
    "INFERRED",
    "UNKNOWN",
    "HARDWARE_TEST_PENDING",
}
CONFIDENCE_ANNOTATIONS = {
    "STRONG_CORROBORATION",
    "PARTIAL_CORROBORATION",
    "EVIDENCE_CONFLICT",
}
FLOATING_REVISIONS = {"main", "master", "HEAD", "latest", "trunk", "develop"}
EEV_0X13_IDLE_BOOLEAN_GUARDS = {
    "no_indoor_demand_implies_op2_zero": False,
    "op2_zero_implies_universal_valve_closed": False,
    "op2_nonzero_implies_indoor_demand": False,
    "universal_idle_raw_value_established": False,
    "model_or_firmware_wide_idle_rule_established": False,
    "calibrated_opening_percentage_established": False,
    "full_open_value_established": False,
    "sibling_system_direction_reported_to_affect_idle_op2": True,
    "raw_segment_preserved": True,
}
EEV_0X13_IDLE_PROVENANCE = {
    "evidence_role": "SUPPLEMENTAL_USER_REPORT",
    "repository": "blues-sechseck/Mitsubishi-WF-RAC-Integration",
    "revision": "966cedaa731b4d28b648f6ab58a1b0a16714c3e3",
    "source": "docs/wf-rac-module-reference.md#54-operation-data-codes",
    "pull_request": 399,
    "discussion": 328,
}
EXTENDED_OBSERVATION_FIELDS = [
    "model_nr_raw",
    "vertical_direction_raw_and_typed",
    "horizontal_direction_raw_and_typed",
    "entrust_typed",
    "error_raw_family_code",
    "cool_hot_judge_raw_and_bit",
    "per_indoor_demand_raw_and_bit",
    "vacant_related_raw_and_bit",
    "self_clean_raw_only",
]
EXTENDED_OBSERVATION_BOOLEAN_GUARDS = {
    "implemented": True,
    "capability_hints_are_separate": True,
    "mutates_basic_hvac_state_or_device_state": False,
    "infers_physical_actuation_or_occupancy": False,
    "adds_matter_attributes_or_clusters": False,
    "adds_writable_intents": False,
}


class ContractError(Exception):
    """A concise contract validation failure."""


def fail(message: str) -> None:
    raise ContractError(message)


def require(condition: bool, message: str) -> None:
    if not condition:
        fail(message)


def is_nonempty_string(value: Any) -> bool:
    return isinstance(value, str) and bool(value.strip())


def check_evidence(value: Any, location: str) -> None:
    require(value in EVIDENCE_LEVELS, f"{location}: invalid evidence level")


def check_reference(reference: Any, index: int) -> None:
    location = f"references[{index}]"
    require(isinstance(reference, dict), f"{location}: expected object")
    for key in ("repository", "revision", "license", "purpose", "authority_boundary"):
        require(is_nonempty_string(reference.get(key)), f"{location}.{key}: required")
    revision = reference["revision"]
    require(revision not in FLOATING_REVISIONS, f"{location}.revision: floating revision")
    require(len(revision) >= 12, f"{location}.revision: must be pinned")
    check_evidence(reference.get("evidence_role"), f"{location}.evidence_role")


def check_fields(contract: dict[str, Any]) -> None:
    fields = contract["device_model_fields"]
    require(isinstance(fields, list) and fields, "device_model_fields: required non-empty list")
    names = set()
    for index, field in enumerate(fields):
        location = f"device_model_fields[{index}]"
        require(isinstance(field, dict), f"{location}: expected object")
        for key in ("canonical_name", "category", "access", "evidence_level", "validation_status", "caveat"):
            require(is_nonempty_string(field.get(key)), f"{location}.{key}: required")
        name = field["canonical_name"]
        require(name not in names, f"{location}.canonical_name: duplicate")
        names.add(name)
        check_evidence(field["evidence_level"], f"{location}.evidence_level")
        if field["evidence_level"] == "CONFIRMED_LOCAL":
            fail(f"{location}.evidence_level: local hardware claim is not allowed")
        require(field["validation_status"] == "HARDWARE_TEST_PENDING", f"{location}.validation_status: must remain pending")
    for required in ("indoor_compressor_demand", "outdoor_compressor_frequency", "direct_cns_spi_compressor_state"):
        require(required in names, f"device_model_fields: missing {required}")
    require("compressorOn" not in names, "device_model_fields: merged compressorOn is forbidden")


def check_identity_and_registration(identity: dict[str, Any]) -> None:
    require(
        identity["distinct_identities"] == ["MAC Address", "Device ID", "Aircon ID", "Operator ID"],
        "identity: identifiers must remain separate",
    )
    device_id = identity["device_id_semantics"]
    require(device_id["role"] == "client_side_identifier", "identity.device_id_semantics.role: mismatch")
    require(device_id["equivalent_to_mac_address"] is False, "identity.deviceId: cannot equal MAC by contract")
    require(device_id["equivalent_to_aircon_id"] is False, "identity.deviceId: cannot equal Aircon ID by contract")
    require(device_id["fixed_uuid_format_required"] is False, "identity.deviceId: fixed UUID is not universal")
    bootstrap = identity["bootstrap"]
    require(bootstrap["command"] == "getDeviceInfo", "identity.bootstrap: must use getDeviceInfo")
    require(bootstrap["canonical_aircon_id_source"] == "device_reported_airconId", "identity.bootstrap: canonical Aircon ID source mismatch")
    account = identity["account_id_relationship"]
    require(account["registration_account_id_source"] == "operatorId", "identity.account_id_relationship: accountId source mismatch")
    require(account["independent_identity"] is False, "identity.accountId: cannot become an independent identity")
    require(account["confidence"] == "STRONG_CORROBORATION", "identity.accountId: corroboration missing")
    safety = identity["account_table_ownership_safety"]
    require(safety["remote_list_is_reliable_enumeration"] is False, "identity.remoteList: cannot be treated as enumeration")
    require(safety["manage_only_own_operator_id"] is True, "identity.account ownership: must be limited to own operator")
    require(safety["auto_delete_unknown_accounts"] is False, "identity.account ownership: unknown accounts cannot be auto-deleted")
    require(safety["table_full_requires_explicit_action"] is True, "identity.account ownership: table-full action must be explicit")


def check_aircon_stat_r2(contract: dict[str, Any]) -> None:
    r2 = contract["aircon_stat_r2"]
    structure = r2["block_structure"]
    require(structure["state_bytes"] == 18, "aircon_stat_r2: state must be 18 bytes")
    require(structure["receive_offset"] == "command_segment_count_derived", "aircon_stat_r2: receive offset must be derived")
    require(structure["receive_raw_state_is_not_command_raw_state"] is True, "aircon_stat_r2: COMMAND/RECEIVE must remain distinct")
    require(structure["set_bits_reconstructable_from_receive"] is False, "aircon_stat_r2: set bits cannot be reconstructed")
    require(r2["runtime_implemented"] is False, "aircon_stat_r2: runtime implementation is out of scope")
    mapping = r2["fixed_state_map"]
    require(len(mapping) == 18 and [item["index"] for item in mapping] == list(range(18)), "aircon_stat_r2: fixed map must cover bytes 0..17")
    for item in mapping:
        require(item["copy_receive"] is False, f"aircon_stat_r2.fixed_state_map[{item['index']}]: must not copy RECEIVE")
    require(mapping[5]["safe_command_default"] == 255, "aircon_stat_r2.byte5: safe command default must be 0xFF")
    require(mapping[9]["receive"].find("per-indoor compressor demand") >= 0, "aircon_stat_r2.byte9: compressor concept mismatch")
    require(mapping[15]["receive"].find("unreliable") >= 0, "aircon_stat_r2.byte15: self-clean reliability boundary missing")
    fixed = r2["advanced_fixed_state_receive"]
    require(fixed["evidence_level"] == "CONFIRMED_UPSTREAM" and fixed["local_validation"] == "HARDWARE_TEST_PENDING" and fixed["read_only"] is True, "aircon_stat_r2.advanced_fixed_state_receive: evidence/read-only boundary mismatch")
    error = fixed["error_state6"]
    require(error["raw_preserved"] is True and error["precedence"] == "high_bit_m_family_else_zero_none_else_e_family" and error["m_code_mask"] == "0x7F" and error["diagnosis"] == "not_universally_established", "aircon_stat_r2.state6: error-family guard mismatch")
    judge = fixed["cool_hot_judge_state8"]
    require(judge["raw_preserved"] is True and judge["observed_bit_mask"] == "0x08" and judge["physical_heating_or_cooling"] == "UNKNOWN" and judge["operation_mode_inference"] is False, "aircon_stat_r2.state8: CoolHotJudge semantic guard mismatch")
    demand = fixed["per_indoor_compressor_demand_state9"]
    require(demand["raw_preserved"] is True and demand["observed_bit_mask"] == "0x02" and demand["outdoor_running_inference"] is False and demand["operation_data_0x11_frequency_equivalence"] is False and demand["independent_of_power"] is True, "aircon_stat_r2.state9: compressor-demand semantic guard mismatch")
    vacant = fixed["vacant_related_state10"]
    require(vacant["raw_preserved"] is True and vacant["observed_bit_mask"] == "0x01" and vacant["physical_occupancy_inference"] is False and vacant["capability_hint_proves_support"] is False, "aircon_stat_r2.state10: Vacant semantic guard mismatch")
    state15 = fixed["state15"]
    require(state15["raw_preserved"] is True and state15["typed_self_clean_cycle_state"] is False and state15["reset_or_start_control"] is False, "aircon_stat_r2.state15: self-clean negative guard mismatch")
    require(r2["network_set_bit_mask_hex"] == "00 00 A2 88 80 00 00 00 00 00 00 10 0A 00 00 00 00 00", "aircon_stat_r2: network mask mismatch")
    require(r2["mode_encoding"]["receive"]["auto"] == "0x00" and r2["mode_encoding"]["command"]["auto"] == "0x20", "aircon_stat_r2: mode encoding mismatch")
    require(r2["fan_encoding"]["receive"]["auto"] == "0x07" and r2["fan_encoding"]["command"]["auto"] == "0x0F", "aircon_stat_r2: fan encoding mismatch")
    require("INTERNAL_REFERENCE_CONFLICT" in r2["documentation_conflict_annotations"], "aircon_stat_r2: conflict annotation missing")
    require(r2["safe_noop_query"]["command_block_not_full_write"] is True and r2["safe_noop_query"]["command_byte_5"] == 255, "aircon_stat_r2: safe no-op boundary mismatch")
    require(r2["unknown_command_byte_policy"]["copy_receive"] is False, "aircon_stat_r2: unknown bytes must not copy RECEIVE")
    require(r2["self_clean"]["supported_control_or_status_established"] is False and r2["self_clean"]["initial_device_model_control"] is False, "aircon_stat_r2: self-clean must remain unresolved")
    require(r2["write_strategy"]["full_write_is_universal_protocol_requirement"] is False and r2["write_strategy"]["selective_delta_or_full_reencode"] == "HARDWARE_TEST_PENDING", "aircon_stat_r2: write strategy boundary mismatch")


def check_operation_data_r3(contract: dict[str, Any]) -> None:
    r3 = contract["operation_data_r3"]
    expected_visibility = {"CONFIRMED_UNSOLICITED_PUSH", "CONFIRMED_QUERY_VALUE", "CONFIRMED_QUERY_RESPONSE_NO_VALUE", "CONFIRMED_QUERY_RESPONSE_UNKNOWN_SEMANTIC", "SPECIAL_APP_EXTENSION", "NO_WF_RAC_HTTP_EVIDENCE"}
    require(set(r3["visibility_values"]) == expected_visibility and r3["visibility_classification_is_separate_from_evidence"] is True, "operation_data_r3: visibility vocabulary mismatch")
    require(r3["raw_segment_fields"] == ["code", "op1", "op2", "op3"], "operation_data_r3: raw OP3 preservation missing")
    query = r3["generic_query"]
    require(query["transport_command"] == "setAirconStat" and query["response_must_be_parsed_from_same_transaction"] is True, "operation_data_r3: query transaction boundary mismatch")
    require(query["response_op1_universal_0x10"] is False and query["op1"] == "0xFF", "operation_data_r3: universal OP1 rule forbidden")
    require(r3["generic_operation_data_write"] == "OUT_OF_SCOPE", "operation_data_r3: generic write must remain out of scope")
    entries = {entry["code"] + entry.get("selector", ""): entry for entry in r3["entries"]}
    require(entries["0x80" + "0x10"]["visibility"] == "CONFIRMED_UNSOLICITED_PUSH", "operation_data_r3.0x80/0x10: visibility mismatch")
    require(entries["0x0C"]["visibility"] == "NO_WF_RAC_HTTP_EVIDENCE" and entries["0x05"]["visibility"] == "NO_WF_RAC_HTTP_EVIDENCE", "operation_data_r3: direct CNS visibility boundary missing")
    require(entries["0x13"]["value_quality"] == "calibrated_open_percentage=false; raw/255 is not calibrated physical percentage", "operation_data_r3.0x13: calibrated percentage boundary mismatch")
    eev_idle = entries["0x13"].get("idle_context_guards")
    require(type(eev_idle) is dict, "operation_data_r3.0x13.idle_context_guards: expected object")
    expected_idle_keys = {
        *EEV_0X13_IDLE_BOOLEAN_GUARDS,
        "scope",
        "local_validation",
        "provenance",
    }
    require(set(eev_idle) == expected_idle_keys, "operation_data_r3.0x13.idle_context_guards: keys mismatch")
    for key, expected in EEV_0X13_IDLE_BOOLEAN_GUARDS.items():
        require(type(eev_idle[key]) is bool, f"operation_data_r3.0x13.idle_context_guards.{key}: expected boolean")
        require(eev_idle[key] is expected, f"operation_data_r3.0x13.idle_context_guards.{key}: mismatch")
    require(type(eev_idle["scope"]) is str and eev_idle["scope"] == "per-indoor", "operation_data_r3.0x13.idle_context_guards.scope: mismatch")
    require(type(eev_idle["local_validation"]) is str and eev_idle["local_validation"] == "HARDWARE_TEST_PENDING", "operation_data_r3.0x13.idle_context_guards.local_validation: mismatch")
    provenance = eev_idle["provenance"]
    require(type(provenance) is dict and set(provenance) == set(EEV_0X13_IDLE_PROVENANCE), "operation_data_r3.0x13.idle_context_guards.provenance: keys mismatch")
    for key, expected in EEV_0X13_IDLE_PROVENANCE.items():
        require(type(provenance[key]) is type(expected) and provenance[key] == expected, f"operation_data_r3.0x13.idle_context_guards.provenance.{key}: mismatch")
    for code, semantic in (("0x1E", "candidate run hours only"), ("0x1F", "candidate fan speed only")):
        no_value = entries[code]
        require(no_value["visibility"] == "CONFIRMED_QUERY_RESPONSE_NO_VALUE", f"operation_data_r3.{code}: response visibility mismatch")
        require(no_value["semantic"] == semantic and no_value["scope"] == "UNKNOWN", f"operation_data_r3.{code}: candidate/scope boundary mismatch")
        require(no_value["response_shape"] == "FF FF FF", f"operation_data_r3.{code}: observed response shape mismatch")
        require(no_value["value_quality"] == "no_usable_value_established; not zero; universally unsupported not established", f"operation_data_r3.{code}: no-value semantics mismatch")
        require(no_value["universally_unsupported"] is False and no_value["universal_sentinel"] is False and no_value["no_value_cause"] == "UNKNOWN", f"operation_data_r3.{code}: unsupported/sentinel/cause boundary mismatch")
        require(no_value["cause_hypothesis"] == "DB6 unit selector is not exposed by the WF-RAC bridge; INFERRED and untested", f"operation_data_r3.{code}: DB6 hypothesis must remain inferred and untested")
        require(no_value["evidence_level"] == "CONFIRMED_UPSTREAM" and no_value["local_validation"] == "HARDWARE_TEST_PENDING", f"operation_data_r3.{code}: evidence boundary mismatch")
    unknown_shapes = {
        "0x0D": "00 FF FF",
        "0x21": "10 FF FF",
        "0x32": "2E 04 FF",
        "0x34": "11 01 04",
        "0x35": "10 00 FF",
    }
    for code, shape in unknown_shapes.items():
        unknown = entries[code]
        require(unknown["visibility"] == "CONFIRMED_QUERY_RESPONSE_UNKNOWN_SEMANTIC", f"operation_data_r3.{code}: query-response visibility mismatch")
        require(unknown["semantic"].startswith("UNKNOWN") and unknown["scope"] == "UNKNOWN" and unknown["value_quality"] == "unknown_semantic", f"operation_data_r3.{code}: unknown semantic/scope/value boundary mismatch")
        require(unknown["response_shape"] == shape and unknown["raw_preserved_fields"] == ["code", "OP1", "OP2", "OP3"], f"operation_data_r3.{code}: observed raw shape/preservation mismatch")
        require(unknown["op1_is_universal_fixed_0x10"] is False and unknown["observed_shape_is_universal_constant"] is False and unknown["ff_is_universal_sentinel"] is False, f"operation_data_r3.{code}: observation was generalized")
        require(unknown["evidence_level"] == "CONFIRMED_UPSTREAM" and unknown["local_validation"] == "HARDWARE_TEST_PENDING", f"operation_data_r3.{code}: evidence boundary mismatch")
    require(entries["0x34"]["op3_participates_in_observed_shape"] is True and entries["0x34"]["single_byte_only_interpretation"] is False, "operation_data_r3.0x34: OP3/multi-byte evidence boundary missing")
    protection = entries["0x7C"]
    protection_guards = {
        "zero_does_not_mean_protection_inactive_or_false",
        "nonzero_meaning_unknown",
        "not_general_protection_active_boolean",
        "not_overload_clamp_boolean",
        "not_speed_limit_frost_defrost_or_generic_fault_boolean",
    }
    require(protection["visibility"] == "CONFIRMED_QUERY_VALUE", "operation_data_r3.0x7C: known query presence missing")
    require(protection["semantic"] == "protection_diagnostic_unknown" and protection["scope"] == "UNKNOWN" and protection["value_quality"] == "unknown_semantic", "operation_data_r3.0x7C: unknown semantic/scope/value guard missing")
    require(set(protection["interpretation_guards"]) == protection_guards, "operation_data_r3.0x7C: negative interpretation guards mismatch")
    require(protection["evidence_level"] == "CONFIRMED_UPSTREAM" and protection["local_validation"] == "HARDWARE_TEST_PENDING", "operation_data_r3.0x7C: evidence boundary mismatch")
    require(entries["0x34"]["semantic"].find("OP3") >= 0, "operation_data_r3.0x34: OP3 preservation missing")
    for entry in r3["entries"]:
        check_evidence(entry["evidence_level"], f"operation_data_r3.entries[{entry['code']}].evidence_level")
        require(entry["local_validation"] == "HARDWARE_TEST_PENDING", f"operation_data_r3.entries[{entry['code']}]: local validation must remain pending")


def check_capability_detection_r4(contract: dict[str, Any]) -> None:
    r4 = contract["capability_detection_r4"]
    require(r4["model_nr_raw_source"] == "AirconStat RECEIVE state[0] & 0x7F" and r4["raw_value_must_be_preserved"] is True, "capability_detection_r4: ModelNrRaw preservation missing")
    for key in ("wire_layout_group_is_separate", "app_capability_group_is_separate", "retail_model_not_derivable", "app_flags_are_not_wire_presence_proof"):
        require(r4[key] is True, f"capability_detection_r4.{key}: boundary missing")
    require(r4["app_operation_data_flag_is_generic_query_gate"] is False, "capability_detection_r4: operation_data flag cannot deny generic query")
    example = r4["model_layout_examples"][0]
    require(example == {"model_nr_raw": 3, "wire_layout_group": 2, "app_capability_group": "zt_2025"}, "capability_detection_r4: raw3/ZT boundary mismatch")
    flags = r4["app_capability_table"]
    require(len(flags) == 5 and flags["3"]["group"] == "zt_2025" and flags["3"]["flags"]["operation_data"] is True, "capability_detection_r4: capability table mismatch")
    require(flags["1"]["flags"]["operation_data"] is False, "capability_detection_r4: raw1 operation_data flag mismatch")
    require(r4["official_app_unknown_fallback"] == "separate_2021" and "conservative" in r4["unknown_model_policy"], "capability_detection_r4: unknown model policy mismatch")
    require("self_clean_operation does not establish remote start/status/control" in r4["optional_feature_gates"]["self_clean"], "capability_detection_r4: self-clean boundary missing")
    require(r4["firmware_metadata_role"] == "compatibility_and_quirk_context_only" and r4["retail_model_derivable_from_wire"] is False, "capability_detection_r4: metadata/model boundary mismatch")
    require(r4["known_protocol_modes"] == ["auto", "cool", "heat", "fan", "dry"] and r4["per_model_hvac_mode_discovery"] == "UNKNOWN" and r4["local_model_mode_support"] == "HARDWARE_TEST_PENDING", "capability_detection_r4: HVAC mode boundary mismatch")
    require(r4["local_validation_status"] == "HARDWARE_TEST_PENDING", "capability_detection_r4: local validation must remain pending")


def check_time_architecture_r5(contract: dict[str, Any]) -> None:
    r5 = contract["time_architecture_r5"]
    esp_reference = next((reference for reference in contract["references"] if reference.get("repository") == "espressif/esp-idf"), None)
    require(esp_reference is not None and esp_reference["revision"] == "0276131402f5383545ce5fc74f71d548fe5f3ffc" and "not WF-RAC protocol authority" in esp_reference["authority_boundary"], "time_architecture_r5: ESP-IDF reference boundary mismatch")
    timestamp = r5["wf_rac_timestamp"]
    for key in ("required", "non_zero", "writes_module_time_global", "client_is_time_source"):
        require(timestamp[key] is True, f"time_architecture_r5.timestamp.{key}: invariant missing")
    require(timestamp["unit"] == "unix_seconds" and timestamp["firmware_parse_64_bit"] is True, "time_architecture_r5.timestamp: unit/width mismatch")
    for key in ("freshness_validation_established", "replay_protection_role_established", "cryptographic_authentication_role_established"):
        require(timestamp[key] is False, f"time_architecture_r5.timestamp.{key}: security role cannot be finalized")
    require(timestamp["fixed_timestamp_fallback_allowed"] is False and timestamp["module_has_independent_rtc"] is False, "time_architecture_r5.timestamp: clock source boundary mismatch")
    require(r5["timezone"]["separate_from_unix_epoch"] is True and r5["timezone"]["exact_runtime_effect"] == "UNKNOWN", "time_architecture_r5: timezone boundary mismatch")
    expires = r5["expires"]
    require(expires["duration"] == "UNKNOWN" and expires["refresh_semantics"] == "UNKNOWN" and expires["universal_schedule_constant"] is False, "time_architecture_r5: expires must remain unknown")
    esp = r5["esp_idf"]
    require(esp["rtc_survives_non_power_on_reset"] is True and esp["power_on_reset_resets_rtc_timer"] is True, "time_architecture_r5: reset boundary mismatch")
    require(esp["sntp_is_optional_time_acquisition_method"] is True and "not WF-RAC protocol authority" in esp["authority_boundary"], "time_architecture_r5: ESP-IDF authority boundary mismatch")
    provider = r5["future_time_provider"]
    for key in ("daily_control_requires_internet", "daily_control_requires_dns", "daily_control_requires_ntp"):
        require(provider[key] is False, f"time_architecture_r5.provider.{key}: daily control dependency forbidden")
    require(provider["time_quality_model_required"] is True, "time_architecture_r5: time quality model is required")
    require(provider["portable_boundary_implemented"] is True, "time_architecture_r5: portable TimeProvider boundary must be implemented")
    require(provider["quality_states"] == ["unavailable", "estimated", "trusted"], "time_architecture_r5: implemented TimeQuality states mismatch")
    require(provider["esp_idf_system_time_adapter_implemented"] is True and provider["explicit_seed_adopt_implemented"] is True, "time_architecture_r5: ESP-IDF system-time adapter boundary must be implemented")
    for key in ("time_acquisition_implemented", "persistence_implemented", "power_loss_recovery_implemented", "sntp_implemented"):
        require(provider[key] is False, f"time_architecture_r5.provider.{key}: acquisition/persistence/recovery/SNTP remains pending")
    require(r5["persisted_checkpoint"]["is_trusted_current_time"] is False, "time_architecture_r5: checkpoint cannot be trusted current time")
    require(r5["power_loss"]["exact_elapsed_wall_time_after_power_loss_without_external_source"] == "unavailable", "time_architecture_r5: power-loss boundary mismatch")
    require(r5["external_rtc"]["selected"] is False and r5["external_rtc"]["required_by_current_architecture"] is False, "time_architecture_r5: external RTC boundary mismatch")
    require(r5["registration_correction"]["unknown_account_deletion"] is False, "time_architecture_r5: ownership safety mismatch")
    require(r5["runtime_implemented"] is False, "time_architecture_r5: runtime implementation is out of scope")


def check_temperature_semantics_r6(contract: dict[str, Any]) -> None:
    r6 = contract["temperature_semantics_r6"]
    require(r6["runtime_implemented"] is False, "temperature_semantics_r6: runtime implementation is out of scope")
    basic = r6["basic_concepts"]
    require(basic["target_setpoint"]["decode"] == "raw / 2 C" and basic["target_setpoint"]["is_ambient_measurement"] is False, "temperature_semantics_r6: target boundary mismatch")
    require(basic["controller_room_temperature"]["is_canonical_0x80_indoor_alias"] is False, "temperature_semantics_r6: controller/ambient alias forbidden")
    require(basic["external_room_temperature_injection"]["no_injection_value"] == "0xFF" and basic["external_room_temperature_injection"]["write_safety"] == "HARDWARE_TEST_PENDING", "temperature_semantics_r6: injection boundary mismatch")
    ambient = r6["network_ambient_0x80"]
    require(ambient["decoder"] == "official Smart M-Air derived lookup table" and ambient["table_count"] == 2 and ambient["entries_per_table"] == 256, "temperature_semantics_r6: network lookup metadata mismatch")
    require(ambient["nonlinear"] is True and ambient["fixed_temperature_increment_per_raw_code"] is False, "temperature_semantics_r6: nonlinear lookup boundary mismatch")
    resolution = r6["representation_layer_resolution"]
    require(resolution["network_decoder_conflict_status"] == "resolved_by_representation_layer" and resolution["direct_cns_formula_applicable_to_wfrac_network_op2"] is False, "temperature_semantics_r6: representation resolution mismatch")
    require(r6["lookup_table_process"]["full_lookup_tables_embedded"] is False, "temperature_semantics_r6: full lookup table embedding forbidden")
    diagnostics = r6["diagnostic_channels"]
    for code in ("0x81", "0x87", "0x85"):
        require(diagnostics[code]["raw_preservable"] is True, f"temperature_semantics_r6.{code}: raw preservation missing")
        require(diagnostics[code]["precision_calibration_guaranteed"] is False if code != "0x85" else diagnostics[code]["low_raw_semantics_universally_established"] is False, f"temperature_semantics_r6.{code}: calibration boundary mismatch")
    require(diagnostics["0x81"]["highest_thermometer_supported_raw_anchor"] == 170 and diagnostics["0x81"]["above_anchor"] == "EXTRAPOLATED / INFERRED", "temperature_semantics_r6.0x81: anchor boundary mismatch")
    require(diagnostics["0x87"]["mode_independent_outlet_semantic"] is False, "temperature_semantics_r6.0x87: outlet semantic boundary mismatch")
    require(diagnostics["0x82"]["raw_only"] is True and diagnostics["0x82"]["reuse_indoor_coil_curve"] is False, "temperature_semantics_r6.0x82: raw-only boundary mismatch")
    require(diagnostics["0xB1"]["raw_only"] is True and diagnostics["0xB1"]["celsius_conversion_established"] is False, "temperature_semantics_r6.0xB1: raw-only boundary mismatch")
    require(r6["matter_mapping"] == "PENDING" and r6["local_validation_status"] == "HARDWARE_TEST_PENDING", "temperature_semantics_r6: pending boundaries missing")


def check_transport_security_r7(contract: dict[str, Any]) -> None:
    r7 = contract["transport_security_r7"]
    require(r7["runtime_implemented"] is False and r7["port"] == 51443, "transport_security_r7: runtime/port boundary mismatch")
    require(r7["initial_detection"]["unknown_device_order"] == ["HTTPS", "HTTP compatibility fallback"] and r7["initial_detection"]["probe_command"] == "getDeviceInfo", "transport_security_r7: HTTPS-first detection mismatch")
    require(r7["mdns"]["advertises_transport_scheme"] is False, "transport_security_r7: mDNS cannot declare scheme")
    sticky = r7["https_sticky"]
    require(sticky["automatic_silent_downgrade_to_http"] is False and sticky["application_refusal_triggers_downgrade"] is False and sticky["transient_transport_failure_permanent_downgrade"] is False, "transport_security_r7: HTTPS sticky boundary mismatch")
    profile = r7["compatibility_profile"]
    require(profile["preferred_tls"] == "TLS 1.2" and profile["preferred_http"] == "HTTP/1.1" and profile["universal_firmware_minimum"] is False, "transport_security_r7: compatibility profile mismatch")
    legacy = r7["legacy_tls"]
    require(legacy["exact_min_tls"] == "UNKNOWN" and legacy["exact_cipher_suite_requirements"] == "UNKNOWN" and legacy["global_security_level_downgrade_allowed"] is False, "transport_security_r7: legacy TLS boundary mismatch")
    cert = r7["certificate"]
    require(cert["self_signed_observed"] is True and cert["cn_ip_mismatch_observed"] is True and cert["server_identity_verification_preferred"] is True, "transport_security_r7: certificate observations/policy mismatch")
    require(cert["certificate_identity_strategy"] == "PENDING_HARDWARE_VALIDATION" and cert["unverified_https_classification"] == "encrypted_unauthenticated_transport" and cert["verify_off_preferred"] is False, "transport_security_r7: certificate assurance boundary mismatch")
    http = r7["http_classification"]
    require(http["confidentiality"] == "none" and http["server_identity"] == "none", "transport_security_r7: HTTP security classification mismatch")
    time = r7["r5_time_boundary"]
    require(time["daily_control_requires_internet"] is False and time["daily_control_requires_dns"] is False and time["daily_control_requires_ntp"] is False and time["tls_identity_verification_must_not_require_public_ntp_for_daily_control"] is True, "transport_security_r7: R5 dependency boundary mismatch")
    auth = r7["authentication_boundaries"]
    require(auth["local_api_mutual_tls_required"] is False and auth["cloud_mqtt_security_is_separate_boundary"] is True and auth["operator_id_is_transport_authentication"] is False, "transport_security_r7: authentication boundary mismatch")
    require(r7["local_validation_status"] == "HARDWARE_TEST_PENDING", "transport_security_r7: local validation must remain pending")


def check_device_model_extended_observation(contract: dict[str, Any]) -> None:
    location = "device_model_extended_observation"
    observation = contract.get(location)
    require(type(observation) is dict, f"{location}: expected object")

    expected_keys = {
        *EXTENDED_OBSERVATION_BOOLEAN_GUARDS,
        "input",
        "fields",
        "matter_projection",
        "local_validation_status",
    }
    require(set(observation) == expected_keys, f"{location}: keys mismatch")

    for key, expected in EXTENDED_OBSERVATION_BOOLEAN_GUARDS.items():
        require(type(observation[key]) is bool, f"{location}.{key}: expected boolean")
        require(observation[key] is expected, f"{location}.{key}: mismatch")

    require(
        type(observation["input"]) is str
        and observation["input"] == "structurally_valid_dual_crc_AirconFrame_RECEIVE_only",
        f"{location}.input: mismatch",
    )
    fields = observation["fields"]
    require(
        type(fields) is list
        and all(type(field) is str for field in fields)
        and fields == EXTENDED_OBSERVATION_FIELDS,
        f"{location}.fields: mismatch",
    )
    require(
        type(observation["matter_projection"]) is str
        and observation["matter_projection"] == "unsupported",
        f"{location}.matter_projection: mismatch",
    )
    require(
        type(observation["local_validation_status"]) is str
        and observation["local_validation_status"] == "HARDWARE_TEST_PENDING",
        f"{location}.local_validation_status: mismatch",
    )


def validate(contract: dict[str, Any]) -> None:
    required_sections = {
        "schema_version",
        "status",
        "project_license",
        "evidence_vocabulary",
        "references",
        "api_envelope",
        "identity_and_registration",
        "device_model_fields",
        "device_model_extended_observation",
        "command_intents",
        "command_intent_boundaries",
        "result_and_error_taxonomy",
    }
    missing = required_sections - contract.keys()
    require(not missing, f"top-level: missing {', '.join(sorted(missing))}")

    evidence = contract["evidence_vocabulary"]
    require(set(evidence["levels"]) == EVIDENCE_LEVELS, "evidence_vocabulary.levels: mismatch")
    require(evidence["current_confirmed_local_count"] == 0, "evidence_vocabulary.current_confirmed_local_count: must be zero")
    require(set(evidence["confidence_annotations"]) == CONFIDENCE_ANNOTATIONS, "confidence annotations: mismatch")
    require(evidence["confidence_annotations_are_not_evidence_levels"] is True, "confidence annotations: must be separate")

    references = contract["references"]
    require(isinstance(references, list) and references, "references: required non-empty list")
    for index, reference in enumerate(references):
        check_reference(reference, index)

    api = contract["api_envelope"]
    require(api["port"] == 51443, "api_envelope.port: expected 51443")
    require(api["path_pattern"] == "/beaver/command/<command>", "api_envelope.path_pattern: mismatch")
    require(api["method"] == "POST", "api_envelope.method: expected POST")
    require(api["result_semantics"] == "command_specific", "api_envelope.result_semantics: must be command-specific")
    require(api["request_fields"]["contents"]["required"] is False, "api_envelope.contents: must be optional")
    binding = api.get("profiled_device_binding")
    runtime = api.get("profiled_runtime_integration")
    runtime_expected = {
        "mode": "explicit_fixed_opt_in",
        "execution": "caller_driven_step",
        "logical_operations_per_step": 1,
        "bootstrap": "once_api1_client_existing_scheme_fallback",
        "bootstrap_physical_attempts_max": 2,
        "read_retry": "bounded_transient_only_confirmed_scheme",
        "write_physical_attempts_max": 1,
        "status": "http200_result0_exact_id_dual_crc",
        "baseline": "fresh_mapped_receive_same_generation_and_scheme",
        "write_admission": "known_profile_v2_requires_bootstrap_mac",
        "lifecycle_fault": "retire_owned_state_no_rebind_or_replay",
        "automatic_rebind": False,
        "automatic_replay": False,
        "automatic_registration": False,
        "legacy_runtime_changed": False,
        "platform_dependency": False,
        "autonomous_scheduler": False,
        "hardware_validation": "HARDWARE_TEST_PENDING",
    }
    require(isinstance(runtime, dict), "profiled runtime: required object")
    require(runtime.keys() == runtime_expected.keys(), "profiled runtime: exact keys required")
    for key, value in runtime_expected.items():
        require(type(runtime[key]) is type(value) and runtime[key] == value,
                f"profiled runtime.{key}: mismatch")
    control = api.get("profiled_control_verification")
    require(isinstance(control, dict), "profiled control: required object")
    control_expected = {
        "scope": "explicit_portable_opt_in",
        "scheme": "confirmed_session_sticky",
        "write_attempts": 1,
        "http_status": 200,
        "application_result": 0,
        "identity": "same_binding_generation_state_cache_endpoint",
        "profile_invalidation": "before_dispatch_and_on_failed_readback",
        "readback": "canonical_id_both_crc_bounded",
        "unknown_readback": "observe_without_write_eligibility",
        "automatic_dispatch": False,
        "registration": False,
        "legacy_changed": False,
        "runtime_integration": False,
        "hardware_validation": "HARDWARE_TEST_PENDING",
    }
    require(control.keys() == control_expected.keys(), "profiled control: exact keys required")
    for key, value in control_expected.items():
        require(type(control[key]) is type(value) and control[key] == value,
                f"profiled control.{key}: mismatch")
    require(isinstance(binding, dict), "profiled device binding: required object")
    binding_expected = {
        "scope": "portable_build_only", "endpoint": "exact_host_and_port",
        "bootstrap": "transport_success_http_200_result_0",
        "status": "bootstrap_identity_and_both_crc_required",
        "failed_bootstrap": "invalidate_bootstrap_and_profile",
        "failed_status": "invalidate_profile",
        "mismatched_status_identity": "invalidate_bootstrap",
        "response_length": "bounded_by_backing_capacity",
        "identity_storage": "caller_owned_distinct_aircon_id_and_optional_mac",
        "reads": "client_operator_and_api_1",
        "v2_set": "bootstrap_mac_api_2_opemode_0",
        "unknown_write": "reject_before_time_and_output",
        "v2_write_requires_bootstrap_mac": True, "automatic_dispatch": False, "automatic_registration": False,
        "legacy_runtime_changed": False, "hardware_validation": "HARDWARE_TEST_PENDING",
    }
    for key, value in binding_expected.items():
        require(key in binding and type(binding[key]) is type(value) and binding[key] == value,
                f"profiled device binding.{key}: mismatch")
    metadata = api.get("profiled_status_metadata")
    require(isinstance(metadata, dict), "profiled status metadata: required object")
    metadata_expected = {
        "paths": ["firmType", "wireless.firmVer", "mcu.firmVer"],
        "model_source": "crc_valid_receive_state_0_mask_0x7f",
        "recognized_types": "strings_and_containers_only",
        "duplicate_recognized_keys": "reject",
        "missing_or_unusable": "unknown_when_required",
        "legacy_parser_unchanged": True,
        "both_crc_required": True,
        "numeric_coercion": False,
        "runtime_binding": False,
        "hardware_validation": "HARDWARE_TEST_PENDING",
    }
    for key, value in metadata_expected.items():
        require(key in metadata and type(metadata[key]) is type(value) and metadata[key] == value,
                f"profiled status metadata.{key}: mismatch")
    profile = api.get("profile_aware_requests")
    require(isinstance(profile, dict), "api_envelope.profile_aware_requests: required object")
    expected = {
        "reads": {"profiles": ["v1", "v2", "unknown"], "api_version": "1.0", "operator_id": "client_operator_id"},
        "v1_writes": {"api_version": "1.0", "operator_id": "client_operator_id", "account_id": "client_operator_id"},
        "v2_writes": {"api_version": "2.0", "operator_id": "module_mac_address", "account_id": "module_mac_address"},
        "opemode_location": "top_level_v2_set_only",
        "unknown_writes": "reject_before_time_sampling",
        "identities_remain_distinct": True,
        "automatic_account_lifecycle": False,
        "runtime_enforcement": False,
        "hardware_validation": "HARDWARE_TEST_PENDING",
    }
    for key, value in expected.items():
        require(key in profile and type(profile[key]) is type(value) and profile[key] == value,
                f"api_envelope.profile_aware_requests.{key}: mismatch")
    require(type(profile.get("v2_set_aircon_stat_opemode")) is int and
            profile["v2_set_aircon_stat_opemode"] == 0, "profile opemode: expected integer zero")
    require(contract["identity_and_registration"].get("account_lifecycle_scope") == "legacy_v1",
            "identity account lifecycle scope mismatch")
    require(contract["identity_and_registration"].get("v2_shared_account_policy") == "profile_aware_requests",
            "identity shared account policy mismatch")

    identity = contract["identity_and_registration"]
    check_identity_and_registration(identity)
    require(identity["operator_id_generation_or_persistence_implemented"] is False, "identity: runtime persistence is forbidden")

    check_fields(contract)
    check_device_model_extended_observation(contract)
    check_aircon_stat_r2(contract)
    check_operation_data_r3(contract)
    check_capability_detection_r4(contract)
    check_time_architecture_r5(contract)
    check_temperature_semantics_r6(contract)
    check_transport_security_r7(contract)

    boundaries = contract["command_intent_boundaries"]
    for key in ("intent_only", "does_not_encode_aircon_stat", "does_not_build_json", "does_not_call_http", "does_not_manage_retry_discovery_socket_or_matter_callbacks"):
        require(boundaries[key] is True, f"command_intent_boundaries.{key}: must be true")

    taxonomy = contract["result_and_error_taxonomy"]
    require(taxonomy["protocol_result_is_command_specific"] is True, "result taxonomy: command-specific rule missing")
    require(taxonomy["global_result_2_meaning_forbidden"] is True, "result taxonomy: global result 2 meaning forbidden")
    contexts = taxonomy["result_two_contexts"]
    for command in ("getDeviceInfo", "getAirconStat", "setAirconStat", "updateAccountInfo", "deleteAccountInfo"):
        require(command in contexts, f"result taxonomy.result_two_contexts: missing {command}")
    require(contexts["getDeviceInfo"] == "UNKNOWN", "result taxonomy: getDeviceInfo result 2 must remain UNKNOWN")
    require(contexts["deleteAccountInfo"] == "UNKNOWN", "result taxonomy: deleteAccountInfo result 2 must remain UNKNOWN")
    require(taxonomy["observed_result_code_family"] == [0, 1, 2, 10, 11, 12, 20, 99, 429], "result taxonomy: observed code family mismatch")
    require(taxonomy["timeout_is_protocol_constant"] is False, "result taxonomy: timeout cannot be universal constant")
    require(taxonomy["retry_count_is_protocol_constant"] is False, "result taxonomy: retry count cannot be universal constant")
    require(taxonomy["tls_verification_policy"] in {"UNKNOWN", "INFERRED", "HARDWARE_TEST_PENDING"}, "result taxonomy.tls_verification_policy: finalized policy is forbidden")
    require(taxonomy["generic_operation_data_write"] == "OUT_OF_SCOPE", "result taxonomy: generic write must be out of scope")

    uncertainties = set(contract["known_uncertainties"])
    require("exact CNS-to-WF-RAC temperature representation transform and local hardware validation" in uncertainties, "known_uncertainties: 0x80 representation boundary missing")
    require("Matter optional feature mapping" in uncertainties, "known_uncertainties: Matter mapping pending")


def main() -> int:
    try:
        with CONTRACT.open("r", encoding="utf-8") as handle:
            contract = json.load(handle)
        require(isinstance(contract, dict), "contract: top-level must be an object")
        validate(contract)
    except FileNotFoundError:
        print(f"FAIL contract: not found at {CONTRACT}", file=sys.stderr)
        return 1
    except json.JSONDecodeError as error:
        print(f"FAIL JSON at line {error.lineno}, column {error.colno}", file=sys.stderr)
        return 1
    except (KeyError, TypeError) as error:
        print(f"FAIL contract structure: {error}", file=sys.stderr)
        return 1
    except ContractError as error:
        print(f"FAIL {error}", file=sys.stderr)
        return 1
    print(f"PASS {CONTRACT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
