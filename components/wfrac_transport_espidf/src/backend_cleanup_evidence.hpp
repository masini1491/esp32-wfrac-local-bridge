#pragma once

#include <optional>

#include "wfrac_transport/owner_lifecycle.hpp"

namespace wfrac_transport::espidf {

enum class BackendCloseResult { succeeded, failed, unknown };

// Convert backend observations only. The caller must obtain close admission
// from AttemptCoordinator before submitting a converted observation.
class BackendCleanupEvidence {
public:
  bool record_close(BackendCloseResult result) {
    if (first_close_) return false;
    first_close_ = result;
    return true;
  }

  // Aggregate API returns are diagnostic, even when they report success.
  bool cleanup_succeeded = false;
  bool destroy_succeeded = false;
  bool retirement_observed = false;
  bool retirement_contradicted = false;
  bool callback_pending = false;
  bool callback_in_flight = false;

  // No value means no close was attempted. Unknown is an attempted close
  // for which the available evidence cannot justify acknowledgement.
  std::optional<CloseObservation> observation() const {
    if (!first_close_) return std::nullopt;
    if (*first_close_ == BackendCloseResult::failed) return CloseObservation::failed;
    if (*first_close_ == BackendCloseResult::succeeded &&
        retirement_observed && !retirement_contradicted &&
        !callback_pending && !callback_in_flight) {
      return CloseObservation::acknowledged;
    }
    return CloseObservation::unknown;
  }

private:
  std::optional<BackendCloseResult> first_close_;
};

} // namespace wfrac_transport::espidf
