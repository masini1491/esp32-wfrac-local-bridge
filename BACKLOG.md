# Cold Registry

Cold coordination only. This surface has **no execution authority**: a Cold item needs current authority/evidence reconciliation, promotion to the Sole Hot in [TASKS.md](TASKS.md), and separate user launch approval. It is not canonical architecture/protocol/evidence truth.

## Committed sequence — current position

R4-A/B/C portable software and P1 ESP-IDF profiled consumer compile/link are closed. P1 evidence: [PR #30](https://github.com/masini1491/esp32-wfrac-local-bridge/pull/30), merged main `449cdace6bc78cc10a205ddfa06547d1e5283229`, [Main Host 49483623068](https://github.com/masini1491/esp32-wfrac-local-bridge/actions/runs/49483623068) PASS, C3/C6 final ELF witnesses 2/2 on accepted identical tree. This is compile/link evidence only. Hot is EMPTY at closure. The user authorized recording the following P2–P6 sequence as Cold coordination, not implementation or execution. Order is a planning dependency, not unconditional admission; reconcile current native architecture/security, evidence and permissions before each stage. Do not promote multiple stages together, infer runtime/hardware authorization, or reopen completed work.

### P2 — Stage 3 Transport Validation — PARKED / BLOCKED

- **Stage 3 / `GATEA-D2` — PARKED / BLOCKED.** `PAUSED__WSL_CODEX_LAUNCHER_PREEXEC_BLOCKED`: original Codex WSL launcher and independent raw-receipt prerequisites remain unresolved. Namespace A3 **0/1 consumed**; Gate A `PENDING/UNPROVEN`; Gate B `HOLD`. The completed portable host work does not advance Stage 3. Original Stage 3 contract and D3/D4 history: [TASKS.md@da8e508](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/da8e508f9a475fd5a13c5b638f363c06556e3785/TASKS.md). Restart requires current governance/evidence reconciliation, fresh scope-specific admission and separate launch approval. After eventual Stage 3 completion, reassess README evidence scope and tracked-line counts against the new revision; the existing dated snapshot is not evergreen.

- P1 does not resolve the Stage 3 safety gate or authorize its launcher, namespace probe, guard, ELF or SDK runtime. Next eligible action is scoped reconciliation of the current blockers and evidence; any one-start A3 or subsequent guard/negative control/target execution needs its own existing safety prerequisites and fresh explicit grant. Preserve historical receipts and bounded attempt accounting. No bypass, assumed isolation, automatic retry, network or hardware.
- Completion prerequisite for P3: independently accepted transport execution/safety evidence appropriate to proposed production use, or a newly authorized, evidence-backed replan; do not infer Gate A/B advancement from compile/link, synthetic host or a single capability probe. ESP-IDF classifier does not establish real scheme_mismatch; actual aggregate timeout, cleanup/quiescence, TLS identity and safe compatibility remain evidence-dependent.

### P3 — Runtime Owner / Scheduler — COLD / NOT_ADMITTED

- Depends on P2 safety prerequisites, current Phase boundary and separate scoped design/admission. Move beyond P1's inert smoke witness only after authorization; define platform-owned noncopyable per-device lifetime, stable distinct storage, single serialized owner, bounded queue/admission, explicit availability and cancellation/retirement behavior. Integrate existing RuntimeOrchestrator, EspHttpTransport and clock/time boundaries without changing portable protocol semantics or introducing reverse dependencies. Use an externally serialized worker design that does not block upstream consumer callbacks, has bounded resources and no overlapping commands or automatic replay.
- Carry P1/R4-C residual: P1 smoke monotonic negative sample saturation to UINT64_MAX is not an immediate fail-closed production design; establish explicit clock-fault handling before dispatch, including first invalid sample, regression and callback/operation boundaries. Consumer must prioritize RuntimeStepReport.error over Outcome. Establish exact task/stack/buffer/lifetime and deadline budgets from evidence, not synthetic witness capacities. Keep one-attempt write, sticky scheme, generation and valid-baseline checks; no uncontrolled scheduling, retries or automatic rebind.
- Gate: separately reviewed bounded design and admitted software/compile/offline verification scope with explicit readiness and failure tests. Actual scheduler/transport execution remains separately gated; no real device, network, credential persistence, registration or Matter authority by this entry.

### P4 — Persistence / Time Adoption — COLD / NOT_ADMITTED

- Depends on accepted P3 ownership/lifecycle contract and separate security review/admission. Assess explicit load/validate/adopt of typed Operator ID, per-device confirmed scheme and historical time checkpoint using existing persistence and ESP-IDF time boundaries. Keep identity, scheme, clock and persistence owners distinct; no implicit cache or clock mutation, no stale checkpoint as trusted current time, no automatic account registration/migration.
- Define corrupt/missing/version mismatch, ownership, failure/recovery and power-loss behavior; protect sensitive IDs, never log/store raw credentials outside authorized policy. Daily local control must not depend on Internet/DNS/NTP. NVS source/compile readiness is not actual NVS execution, confidentiality, durability or encrypted storage approval; production secret-at-rest and time acquisition policy require independent evidence.
- Gate: scoped design and software/compile tests first; actual persistence/time adoption, power-loss tests and security hardening require distinct admission and execution approval.

### P5 — Matter Runtime Integration — COLD / NOT_ADMITTED

- Depends on accepted P3/P4 integration and current transport/security evidence. Reconcile existing SDK-free RAC mapping contract before a scoped ESP-Matter/ESP-IDF consumer design. Keep adapter -> Device Model direction, map authoritative observation/availability to supported attributes, route writes to bounded runtime admission; no direct raw API, IDs, sockets, retry or optimistic observed values. ESP32-C6 primary, ESP32-C3 compatibility only as supported by verified target/toolchain; Matter-over-Wi-Fi primary.
- Gate: separately approved dependency/version/license and endpoint/cluster conformance design, bounded build/link and offline validation. Actual stack, commissioning/fabric/network, secrets, multi-device bridging and hardware execution require separate explicit admission; unsupported functionality remains unknown/unsupported, not invented.

### P6 — Staged Real-device Validation — COLD / HARDWARE_TEST_PENDING

- Preserve the existing first read-only probe as the initial hardware tranche, not a blanket production control test. Production integration acceptance depends on the relevant P2–P5 gates; a separately authorized earlier diagnostic read-only probe may be reconciled when safe prerequisites are independently established, without admitting other stages. Subsequent status, control/write, recovery and Matter hardware validation each need separate device-specific evidence, safety review, scope and explicit authorization. No physical actuation claim from CI or observation convergence alone.

#### First real WF-RAC read-only probe — existing bounded candidate

- Goal：在明確 target/board/FQBN/device identity、endpoint/scheme/time seed/trust inputs與使用者 hardware/network authorization成立後，執行 bounded、read-only `getDeviceInfo` probe。
- Trigger / scope：先讀 current Git/AGENTS/TASKS/evidence、diagnostic firmware、classifier/parser與直接 caller；只使用 one-shot read-only path，收集最小必要 target evidence。
- Existing evidence：2026-09-02 PC observed profile 可作 plain HTTP `:51443` read-only baseline；不構成 ESP32 hardware/network PASS，也不建立通用 scheme、HTTPS 或 firmware 行為。
- Exclusions：不得 insecure TLS、auto downgrade、write command、registration、polling、Matter；不得輸出或保存 credentials/operator/cert material。Hardware/network authorization不自動授權 repository mutation。
- Completion gate：真實 ESP32 target取得符合 evidence contract的 read-only `getDeviceInfo`結果；失敗依 evidence分類，不猜 root cause。後續 `getAirconStat`另行 admission。

## CANDIDATE — Other newly evidenced software-only residuals

- Only admit when new current upstream/local evidence creates a separate bounded, verifiable software-only tranche.
- Do not manufacture speculative decoder/control work for completeness.
