#include "wfrac_api/api_request.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

#include "wfrac_protocol/aircon_stat.hpp"
#include "wfrac_protocol/base64.hpp"

namespace wfrac_api {
namespace {

constexpr char kGetDeviceInfoPath[] = "/beaver/command/getDeviceInfo";
constexpr char kGetAirconStatPath[] = "/beaver/command/getAirconStat";
constexpr char kSetAirconStatPath[] = "/beaver/command/setAirconStat";
constexpr char kUpdateAccountInfoPath[] = "/beaver/command/updateAccountInfo";
constexpr char kDeleteAccountInfoPath[] = "/beaver/command/deleteAccountInfo";

enum class RequestKind { get_device_info, get_aircon_stat, set_aircon_stat, update_account_info, delete_account_info };

const char* command_name(RequestKind kind) {
  switch (kind) {
    case RequestKind::get_device_info: return "getDeviceInfo";
    case RequestKind::get_aircon_stat: return "getAirconStat";
    case RequestKind::set_aircon_stat: return "setAirconStat";
    case RequestKind::update_account_info: return "updateAccountInfo";
    case RequestKind::delete_account_info: return "deleteAccountInfo";
  }
  return "";
}

const char* request_path(RequestKind kind) {
  switch (kind) {
    case RequestKind::get_device_info: return kGetDeviceInfoPath;
    case RequestKind::get_aircon_stat: return kGetAirconStatPath;
    case RequestKind::set_aircon_stat: return kSetAirconStatPath;
    case RequestKind::update_account_info: return kUpdateAccountInfoPath;
    case RequestKind::delete_account_info: return kDeleteAccountInfoPath;
  }
  return nullptr;
}

bool non_empty(const char* value) { return value != nullptr && value[0] != '\0'; }

bool valid_utf8(const char* value) {
  if (value == nullptr) return false;
  const auto* cursor = reinterpret_cast<const uint8_t*>(value);
  while (*cursor != 0U) {
    const uint8_t first = *cursor;
    std::size_t length = 0U;
    uint32_t code_point = 0U;
    if (first <= 0x7FU) {
      ++cursor;
      continue;
    } else if (first >= 0xC2U && first <= 0xDFU) {
      length = 2U;
      code_point = first & 0x1FU;
    } else if (first >= 0xE0U && first <= 0xEFU) {
      length = 3U;
      code_point = first & 0x0FU;
    } else if (first >= 0xF0U && first <= 0xF4U) {
      length = 4U;
      code_point = first & 0x07U;
    } else {
      return false;
    }
    for (std::size_t index = 1U; index < length; ++index) {
      const uint8_t continuation = cursor[index];
      if (continuation == 0U || (continuation & 0xC0U) != 0x80U) return false;
      code_point = (code_point << 6U) | (continuation & 0x3FU);
    }
    if ((length == 2U && code_point < 0x80U) || (length == 3U && code_point < 0x800U) ||
        (length == 4U && code_point < 0x10000U) || (code_point >= 0xD800U && code_point <= 0xDFFFU) ||
        code_point > 0x10FFFFU) {
      return false;
    }
    cursor += length;
  }
  return true;
}

void reset_request(ApiRequestView* request) {
  if (request != nullptr) *request = {};
}

bool checked_add(std::size_t left, std::size_t right, std::size_t* output) {
  if (left > std::numeric_limits<std::size_t>::max() - right) return false;
  *output = left + right;
  return true;
}

bool append_size(std::size_t amount, std::size_t* total) {
  std::size_t next = 0;
  if (!checked_add(*total, amount, &next)) return false;
  *total = next;
  return true;
}

bool escaped_size(const char* value, std::size_t* size) {
  std::size_t total = 0;
  for (const unsigned char* cursor = reinterpret_cast<const unsigned char*>(value); *cursor != 0U; ++cursor) {
    const std::size_t encoded = (*cursor == '"' || *cursor == '\\' || *cursor == '\b' || *cursor == '\f' ||
                                 *cursor == '\n' || *cursor == '\r' || *cursor == '\t')
                                    ? 2U
                                    : (*cursor < 0x20U ? 6U : 1U);
    if (!append_size(encoded, &total)) return false;
  }
  *size = total;
  return true;
}

std::size_t positive_decimal_size(int64_t value) {
  std::size_t count = 1U;
  while (value >= 10) {
    value /= 10;
    ++count;
  }
  return count;
}

bool append_literal_size(const char* literal, std::size_t* total) {
  std::size_t length = 0;
  while (literal[length] != '\0') ++length;
  return append_size(length, total);
}

bool calculate_size(RequestKind kind, const ApiClientContext& context, const char* aircon_id, const char* timezone,
                    int64_t timestamp, std::size_t base64_size, std::size_t* total, bool v2_set) {
  std::size_t api_version_size = 0;
  std::size_t device_id_size = 0;
  std::size_t operator_id_size = 0;
  std::size_t aircon_id_size = 0;
  std::size_t timezone_size = 0;
  if (!escaped_size(context.api_version, &api_version_size) || !escaped_size(context.device_id, &device_id_size) ||
      !escaped_size(context.operator_id, &operator_id_size) ||
      (aircon_id != nullptr && !escaped_size(aircon_id, &aircon_id_size)) ||
      (timezone != nullptr && !escaped_size(timezone, &timezone_size))) {
    return false;
  }

  std::size_t size = 0;
  const char* command = command_name(kind);
  if (!append_literal_size("{\"apiVer\":\"", &size) || !append_size(api_version_size, &size) ||
      !append_literal_size("\",\"command\":\"", &size) || !append_literal_size(command, &size) ||
      !append_literal_size("\",\"deviceId\":\"", &size) || !append_size(device_id_size, &size) ||
      !append_literal_size("\",\"operatorId\":\"", &size) || !append_size(operator_id_size, &size) ||
      !append_literal_size("\",\"timestamp\":", &size) || !append_size(positive_decimal_size(timestamp), &size)) {
    return false;
  }
  if (v2_set && !append_literal_size(",\"opemode\":0", &size)) return false;
  if (kind == RequestKind::get_device_info) {
    if (!append_literal_size("}", &size)) return false;
  } else if (kind == RequestKind::get_aircon_stat) {
    if (!append_literal_size(",\"contents\":{\"airconId\":\"", &size) || !append_size(aircon_id_size, &size) ||
        !append_literal_size("\"}}", &size)) {
      return false;
    }
  } else if (kind == RequestKind::set_aircon_stat &&
             (!append_literal_size(",\"contents\":{\"airconId\":\"", &size) || !append_size(aircon_id_size, &size) ||
             !append_literal_size("\",\"airconStat\":\"", &size) || !append_size(base64_size, &size) ||
             !append_literal_size("\"}}", &size))) {
    return false;
  } else if (kind == RequestKind::update_account_info &&
             (!append_literal_size(",\"contents\":{\"accountId\":\"", &size) || !append_size(operator_id_size, &size) ||
              !append_literal_size("\",\"airconId\":\"", &size) || !append_size(aircon_id_size, &size) ||
              !append_literal_size("\",\"remote\":0,\"timezone\":\"", &size) || !append_size(timezone_size, &size) ||
              !append_literal_size("\"}}", &size))) {
    return false;
  } else if (kind == RequestKind::delete_account_info &&
             (!append_literal_size(",\"contents\":{\"accountId\":\"", &size) || !append_size(operator_id_size, &size) ||
              !append_literal_size("\",\"airconId\":\"", &size) || !append_size(aircon_id_size, &size) ||
              !append_literal_size("\"}}", &size))) {
    return false;
  }
  *total = size;
  return true;
}

void append_literal(const char* literal, uint8_t* output, std::size_t* cursor) {
  while (*literal != '\0') output[(*cursor)++] = static_cast<uint8_t>(*literal++);
}

void append_escaped(const char* value, uint8_t* output, std::size_t* cursor) {
  constexpr char kHex[] = "0123456789ABCDEF";
  for (const unsigned char* input = reinterpret_cast<const unsigned char*>(value); *input != 0U; ++input) {
    switch (*input) {
      case '"': append_literal("\\\"", output, cursor); break;
      case '\\': append_literal("\\\\", output, cursor); break;
      case '\b': append_literal("\\b", output, cursor); break;
      case '\f': append_literal("\\f", output, cursor); break;
      case '\n': append_literal("\\n", output, cursor); break;
      case '\r': append_literal("\\r", output, cursor); break;
      case '\t': append_literal("\\t", output, cursor); break;
      default:
        if (*input < 0x20U) {
          output[(*cursor)++] = '\\';
          output[(*cursor)++] = 'u';
          output[(*cursor)++] = '0';
          output[(*cursor)++] = '0';
          output[(*cursor)++] = static_cast<uint8_t>(kHex[*input >> 4U]);
          output[(*cursor)++] = static_cast<uint8_t>(kHex[*input & 0x0FU]);
        } else {
          output[(*cursor)++] = *input;
        }
        break;
    }
  }
}

void append_positive_decimal(int64_t value, uint8_t* output, std::size_t* cursor) {
  char digits[20]{};
  std::size_t count = 0;
  do {
    digits[count++] = static_cast<char>('0' + (value % 10));
    value /= 10;
  } while (value != 0);
  while (count != 0U) output[(*cursor)++] = static_cast<uint8_t>(digits[--count]);
}

ApiRequestError validate_context(const ApiClientContext& context, ITimeProvider* time_provider,
                                 wfrac_protocol::MutableByteView output, ApiRequestView* request) {
  if (request == nullptr || time_provider == nullptr || output.data == nullptr || !non_empty(context.api_version) ||
      !non_empty(context.device_id) || !non_empty(context.operator_id)) {
    return ApiRequestError::invalid_argument;
  }
  return ApiRequestError::none;
}

ApiRequestError validate_time(ITimeProvider* provider, TimeSample* sample) {
  *sample = provider->now();
  if (sample->quality == TimeQuality::unavailable) return ApiRequestError::time_unavailable;
  if (sample->unix_seconds <= 0) return ApiRequestError::invalid_timestamp;
  return ApiRequestError::none;
}

ApiRequestError build_request(RequestKind kind, const ApiClientContext& context, const char* aircon_id, const char* timezone,
                              wfrac_protocol::ByteView raw_aircon_stat, ITimeProvider* time_provider,
                              wfrac_protocol::MutableByteView output, ApiRequestView* request, bool v2_set = false) {
  reset_request(request);
  const ApiRequestError context_error = validate_context(context, time_provider, output, request);
  if (context_error != ApiRequestError::none) return context_error;
  if (kind != RequestKind::get_device_info && !non_empty(aircon_id)) return ApiRequestError::invalid_argument;
  if (kind == RequestKind::update_account_info && !non_empty(timezone)) return ApiRequestError::invalid_argument;
  if (!valid_utf8(context.api_version) || !valid_utf8(context.device_id) || !valid_utf8(context.operator_id) ||
      (aircon_id != nullptr && !valid_utf8(aircon_id)) || (timezone != nullptr && !valid_utf8(timezone))) {
    return ApiRequestError::invalid_argument;
  }

  std::size_t base64_size = 0;
  if (kind == RequestKind::set_aircon_stat) {
    if (raw_aircon_stat.data == nullptr || raw_aircon_stat.size == 0U) return ApiRequestError::invalid_argument;
    wfrac_protocol::AirconFrameView frame{};
    if (wfrac_protocol::parse_aircon_stat(raw_aircon_stat, &frame) != wfrac_protocol::FrameError::none ||
        !frame.command.crc_valid || !frame.receive.crc_valid) {
      return ApiRequestError::invalid_aircon_stat;
    }
    base64_size = wfrac_protocol::base64_encoded_size(raw_aircon_stat.size);
    if (base64_size == 0U) return ApiRequestError::size_overflow;
  }

  TimeSample sample{};
  const ApiRequestError time_error = validate_time(time_provider, &sample);
  if (time_error != ApiRequestError::none) return time_error;

  std::size_t required_size = 0;
  if (!calculate_size(kind, context, aircon_id, timezone, sample.unix_seconds, base64_size, &required_size, v2_set)) {
    return ApiRequestError::size_overflow;
  }
  if (required_size > output.size) return ApiRequestError::output_too_small;

  std::size_t cursor = 0;
  append_literal("{\"apiVer\":\"", output.data, &cursor);
  append_escaped(context.api_version, output.data, &cursor);
  append_literal("\",\"command\":\"", output.data, &cursor);
  append_literal(command_name(kind), output.data, &cursor);
  append_literal("\",\"deviceId\":\"", output.data, &cursor);
  append_escaped(context.device_id, output.data, &cursor);
  append_literal("\",\"operatorId\":\"", output.data, &cursor);
  append_escaped(context.operator_id, output.data, &cursor);
  append_literal("\",\"timestamp\":", output.data, &cursor);
  append_positive_decimal(sample.unix_seconds, output.data, &cursor);
  if (v2_set) append_literal(",\"opemode\":0", output.data, &cursor);
  if (kind == RequestKind::get_device_info) {
    append_literal("}", output.data, &cursor);
  } else if (kind == RequestKind::get_aircon_stat) {
    append_literal(",\"contents\":{\"airconId\":\"", output.data, &cursor);
    append_escaped(aircon_id, output.data, &cursor);
    append_literal("\"}}", output.data, &cursor);
  } else if (kind == RequestKind::set_aircon_stat) {
    append_literal(",\"contents\":{\"airconId\":\"", output.data, &cursor);
    append_escaped(aircon_id, output.data, &cursor);
    append_literal("\",\"airconStat\":\"", output.data, &cursor);
    std::size_t encoded_size = 0;
    if (wfrac_protocol::base64_encode(raw_aircon_stat, {output.data + cursor, base64_size}, &encoded_size) !=
            wfrac_protocol::Base64Error::none ||
        encoded_size != base64_size) {
      reset_request(request);
      return ApiRequestError::base64_failure;
    }
    cursor += encoded_size;
    append_literal("\"}}", output.data, &cursor);
  } else if (kind == RequestKind::update_account_info) {
    append_literal(",\"contents\":{\"accountId\":\"", output.data, &cursor);
    append_escaped(context.operator_id, output.data, &cursor);
    append_literal("\",\"airconId\":\"", output.data, &cursor);
    append_escaped(aircon_id, output.data, &cursor);
    append_literal("\",\"remote\":0,\"timezone\":\"", output.data, &cursor);
    append_escaped(timezone, output.data, &cursor);
    append_literal("\"}}", output.data, &cursor);
  } else {
    append_literal(",\"contents\":{\"accountId\":\"", output.data, &cursor);
    append_escaped(context.operator_id, output.data, &cursor);
    append_literal("\",\"airconId\":\"", output.data, &cursor);
    append_escaped(aircon_id, output.data, &cursor);
    append_literal("\"}}", output.data, &cursor);
  }
  request->path = request_path(kind);
  request->body = {output.data, cursor};
  request->timestamp = sample.unix_seconds;
  request->time_quality = sample.quality;
  return ApiRequestError::none;
}

}  // namespace

namespace {
ApiRequestError build_profiled(RequestKind kind, const ProfiledApiContext& context, const char* aircon_id,
                               const char* timezone, wfrac_protocol::ByteView raw, ITimeProvider* time,
                               wfrac_protocol::MutableByteView output, ApiRequestView* request) {
  reset_request(request);
  const bool read = kind == RequestKind::get_device_info || kind == RequestKind::get_aircon_stat;
  if (context.profile != AccountProfile::unknown && context.profile != AccountProfile::v1 &&
      context.profile != AccountProfile::v2) return ApiRequestError::invalid_argument;
  if (!read && context.profile == AccountProfile::unknown) return ApiRequestError::invalid_argument;
  const bool v2 = !read && context.profile == AccountProfile::v2;
  const ApiClientContext legacy{v2 ? "2.0" : "1.0", context.device_id,
                                v2 ? context.module_mac_address : context.client_operator_id};
  return build_request(kind, legacy, aircon_id, timezone, raw, time, output, request,
                       v2 && kind == RequestKind::set_aircon_stat);
}
}  // namespace

ApiRequestError build_profiled_get_device_info_request(const ProfiledApiContext& c, ITimeProvider* t,
                                                       wfrac_protocol::MutableByteView o, ApiRequestView* r) {
  return build_profiled(RequestKind::get_device_info, c, nullptr, nullptr, {}, t, o, r);
}
ApiRequestError build_profiled_get_aircon_stat_request(const ProfiledApiContext& c, const char* id, ITimeProvider* t,
                                                       wfrac_protocol::MutableByteView o, ApiRequestView* r) {
  return build_profiled(RequestKind::get_aircon_stat, c, id, nullptr, {}, t, o, r);
}
ApiRequestError build_profiled_set_aircon_stat_request(const ProfiledApiContext& c, const char* id,
    wfrac_protocol::ByteView raw, ITimeProvider* t, wfrac_protocol::MutableByteView o, ApiRequestView* r) {
  return build_profiled(RequestKind::set_aircon_stat, c, id, nullptr, raw, t, o, r);
}
ApiRequestError build_profiled_update_account_info_request(const ProfiledApiContext& c, const char* id, const char* zone,
    ITimeProvider* t, wfrac_protocol::MutableByteView o, ApiRequestView* r) {
  return build_profiled(RequestKind::update_account_info, c, id, zone, {}, t, o, r);
}
ApiRequestError build_profiled_delete_account_info_request(const ProfiledApiContext& c, const char* id,
    ITimeProvider* t, wfrac_protocol::MutableByteView o, ApiRequestView* r) {
  return build_profiled(RequestKind::delete_account_info, c, id, nullptr, {}, t, o, r);
}

ApiRequestError build_get_device_info_request(const ApiClientContext& context, ITimeProvider* time_provider,
                                              wfrac_protocol::MutableByteView output, ApiRequestView* request) {
  return build_request(RequestKind::get_device_info, context, nullptr, nullptr, {}, time_provider, output, request);
}

ApiRequestError build_get_aircon_stat_request(const ApiClientContext& context, const char* aircon_id,
                                              ITimeProvider* time_provider, wfrac_protocol::MutableByteView output,
                                              ApiRequestView* request) {
  return build_request(RequestKind::get_aircon_stat, context, aircon_id, nullptr, {}, time_provider, output, request);
}

ApiRequestError build_set_aircon_stat_request(const ApiClientContext& context, const char* aircon_id,
                                              wfrac_protocol::ByteView raw_aircon_stat, ITimeProvider* time_provider,
                                              wfrac_protocol::MutableByteView output, ApiRequestView* request) {
  return build_request(RequestKind::set_aircon_stat, context, aircon_id, nullptr, raw_aircon_stat, time_provider,
                       output, request);
}

ApiRequestError build_update_account_info_request(const ApiClientContext& context, const char* aircon_id,
                                                  const char* timezone, ITimeProvider* time_provider,
                                                  wfrac_protocol::MutableByteView output, ApiRequestView* request) {
  return build_request(RequestKind::update_account_info, context, aircon_id, timezone, {}, time_provider, output,
                       request);
}

ApiRequestError build_delete_account_info_request(const ApiClientContext& context, const char* aircon_id,
                                                  ITimeProvider* time_provider, wfrac_protocol::MutableByteView output,
                                                  ApiRequestView* request) {
  return build_request(RequestKind::delete_account_info, context, aircon_id, nullptr, {}, time_provider, output,
                       request);
}

}  // namespace wfrac_api
