#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wfrac_api {

enum class AccountProfile { unknown, v1, v2 };
enum class FirmwareBranch { unknown, wf_rac, wf_rac_https, wcbn4612l };

// Views preserve caller-owned metadata; the caller retains their storage.
struct FirmwareMetadata {
  FirmwareBranch branch = FirmwareBranch::unknown;
  bool has_raw_model = false;
  uint8_t raw_model = 0;
  std::string_view wireless{};
  std::string_view mcu{};
};

struct ProfileDecision {
  FirmwareMetadata metadata{};
  AccountProfile profile = AccountProfile::unknown;
};

inline bool parse_firmware_revision(std::string_view text, uint16_t* value) {
  if (value == nullptr || text.empty() || text.size() > 5U) return false;
  uint32_t parsed = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    parsed = parsed * 10U + static_cast<uint32_t>(c - '0');
    if (parsed > 65535U) return false;
  }
  *value = static_cast<uint16_t>(parsed);
  return true;
}

inline ProfileDecision decide_account_profile(FirmwareMetadata metadata) {
  ProfileDecision result{metadata, AccountProfile::unknown};
  if ((metadata.branch != FirmwareBranch::wf_rac &&
       metadata.branch != FirmwareBranch::wf_rac_https &&
       metadata.branch != FirmwareBranch::wcbn4612l) ||
      !metadata.has_raw_model ||
      (metadata.raw_model != 0U && metadata.raw_model != 1U &&
       metadata.raw_model != 2U && metadata.raw_model != 3U &&
       metadata.raw_model != 64U)) return result;

  uint16_t selected = 0;
  if (!parse_firmware_revision(metadata.raw_model == 3U ? metadata.wireless : metadata.mcu, &selected)) return result;
  const bool v2 = metadata.raw_model == 3U ? selected >= 40U
      : ((selected >= 140U && selected <= 199U) || (selected >= 220U && selected <= 299U));
  if (!v2) {
    uint16_t wireless = 0;
    uint16_t mcu = 0;
    const bool reported_tuple =
        parse_firmware_revision(metadata.wireless, &wireless) &&
        parse_firmware_revision(metadata.mcu, &mcu) &&
        ((metadata.branch == FirmwareBranch::wf_rac && wireless == 10U && mcu == 142U) ||
         (metadata.branch == FirmwareBranch::wf_rac_https && wireless == 33U && mcu == 222U) ||
         (metadata.branch == FirmwareBranch::wcbn4612l && wireless == 54U && mcu == 999U));
    if (reported_tuple) return result;
  }
  result.profile = v2 ? AccountProfile::v2 : AccountProfile::v1;
  return result;
}

}  // namespace wfrac_api
