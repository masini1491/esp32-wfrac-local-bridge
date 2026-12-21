# ESP32-C3 offline W01/W05 diagnostic candidate

This build-only candidate targets an ESP32-C3 Super Mini. It uses the pinned ESP-IDF HTTP parser, default event loop and bounded in-memory transport. It starts no Wi-Fi and has no real network or device inputs. Each boot emits `C3_OFFLINE_PROBE`, exactly one W01 and W05 verdict and observation, followed by `C3_OFFLINE_COMPLETE result=PASS` only after both cases pass. Missing fields, reset/truncation, missing completion, FAIL or EVIDENCE_GAP are not PASS. A safe terminal task waits without retrying.

The CI artifact contains the build's bootloader, partition table, app, generated `flasher_args.json`, `flash_args`, effective configuration, version metadata and SHA-256 manifest. Verify the manifest and generated arguments against the exact reviewed build before any separately authorized board-specific flash. This artifact is for subsequent flash review; actual device operation and runtime acceptance remain NOT_RUN.
