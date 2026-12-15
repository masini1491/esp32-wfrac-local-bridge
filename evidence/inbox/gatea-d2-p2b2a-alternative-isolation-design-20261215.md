# GATEA-D2 / P2-B2a — Alternative isolation architecture (2026-12-15)

**DESIGN_DRAFT_READY_FOR_INDEPENDENT_REVIEW.** Noncanonical proposal; no implementation, privileged operation or execution authority. B2a sole Hot; B2b/B2c/B3 and later stages Cold. Stage 3 PARKED/BLOCKED, Gate A PENDING/UNPROVEN, Gate B HOLD, WSL A3 0/1, library PRESERVED.

## 1. Evidence and authority

Design baseline main `153d67766651e73f1f9d80f62d9902e524529642`, Playbook `2e6e493a6cec9dc777413ba7da8af233d8a98f85`. Native AGENTS/security/architecture and [original Stage D](gatea-d2-stageD-zero-egress-enforcement-design-20261030.md) (blob 585400e927d1a666ea876b24a71b80d12a97e65a) govern; [fixture contract](../../tests/espidf_http_client_integration_gatea_d2/README.md) build-only, six cases NOT_RUN.

CONFIRMED_LOCAL: B1 closure 13ea36bc81b9250d3e95e9e19db8a43fa1d77668, [CI 49517608750](https://github.com/masini1491/esp32-wfrac-local-bridge/actions/runs/49517608750) 25/25 PASS. [B1 run 49516099338](https://github.com/masini1491/esp32-wfrac-local-bridge/actions/runs/49516099338), job 152443041866, attempt 1, artifact 16865739390, budget 1/1 consumed. This session independently re-read the retained 2530-byte original ZIP in Python: archive digest d4d2bf319af69dac64a0a57be3ac79907f5cb4e4cd6c6d92dae92b82d2cb0c99, exact five safe members, CRC, member lengths/digests, manifest/run identity and receipt assertions PASS. stderr: unshare: write failed /proc/self/uid_map: Operation not permitted (newline terminated). Exit 1/raw wait 256, no signal, 12ms, stdout empty, capture complete, cleanup verified by supervisor, host mount unchanged, scratch removed; no child setup/mount/filter. BACKLOG records complete hashes and expiration 2027-01-14 10:13:15 UTC. Receipt is not independent observation of remote processes.

Past runner only: Ubuntu 24.04 image 20261129.29.1, x86_64 kernel 7.0.0-1020-azure, util-linux 2.39.3, UID/GID 1001, effective caps zero; AppArmor enabled/unconfined/restrict_unprivileged_userns=1, clone=1/max=58121. Seccomp mode 0, NNP 0, nonempty capability bounding set; not final guard proof. B1 mapping denial compatible with AppArmor restriction, exact cause UNKNOWN. GitHub documents administrative privilege on standard hosted VM [S1]; Ubuntu documents unprivileged user namespace restrictions [S2]; neither proves fresh runner capability nor authorizes sudo. No rootless retry.

## 2. Decision alternatives

A (preferred): bounded trusted privileged setup on fresh standard Ubuntu 24.04 VM; retain user/mount/net/PID/IPC/UTS namespaces, then fully unprivileged execution. Preserve global security policy. Mapping/ownership/LSM/cleanup feasibility UNKNOWN. Privileged helper expands TCB and requires independent review and explicit approval.

B (reserve): scoped AppArmor profile + reviewed rootless launcher. Requires policy identity/lifetime/host impact analysis and separate authority; not automatic fallback. Bubblewrap/NsJail/container tooling introduces dependencies and review surface; availability is not established by docs. Network-none alone is inadequate. No install or profile modification.

C (rejected by default): omit user namespace. Loses separate UID/GID and capability scoping [S3], potentially increasing initial-namespace impact of setup errors. Nonroot identity, seccomp and minimal mounts alone do not prove equivalent protection. Requires explicit threat/control gap analysis, demonstrated compensating equivalence, independent review and user approval. Never fallback from A on failure. No global AppArmor/sysctl relaxation, downgrade, privileged target or repeated B1.

Carry A into B2b review only. Concrete launcher binary, numeric mappings, policy bytes and commands remain OPEN. No executable setup recipe.

## 3. Trust boundary and lifecycle requirements

Outside supervisor and CI domain: CI service connectivity is outside zero-egress subject boundary. Pin exact main/workflow/input hashes; no elevated PR code. Minimal permissions, fresh VM, one manual execution subject to later authority. No credentials, runner workspace, host sockets or Git/action tokens in subject. Outside supervisor owns evidence and watchdog, not target.

Trusted setup: only minimal reviewed helper and required teardown authority. Exact source/binary/dependency/policy identity, immutable staging, sanitized environment, no user-writable inputs interpreted as privileged code, no shell evaluation. Bind verification to actual executed bytes and prevent substitution/TOCTOU. Any retained privileged cleanup/supervisor role must be justified, bounded and unreachable by subject requests. No privilege outside agreed setup and cleanup lifetime.

Namespace mapping: preserve six distinct namespaces. Parent mapping authority, one-time mapping/group restrictions, namespace ownership and setup ordering require review [S3]. Target nonzero UID/GID inside and outside, distinct from host root and credential-bearing runner identity; dedicated nonoverlapping identities must be demonstrably available without account-policy edits. Verify actual mapping and ownership, not inode alone. Numeric mapping and group-clear ordering OPEN; reject saved-ID, unmapped, overlapping or root ambiguity. No mount setup before private propagation and verified namespace identity.

Filesystem/network: minimal read-only pinned ELF/loader/libraries and required metadata, bounded private scratch, no old-root/host directory FD escape, host home/workspace/proc/sys or resolver sockets. Explicit inert device access only. PID-local proc only if justified. Exact effective mount list/private propagation; no host mount side effects. Fresh net namespace, no external interfaces/routes, verify loopback state/IPv4/IPv6 metadata without traffic; deny socket operations including loopback independently of netns. Private IPC/UTS; no inherited host IPC or ring descriptors.

Privilege drop: verify all real/effective/saved/fs IDs, supplementary groups empty, effective/permitted/inheritable/ambient/bounding capabilities empty, securebits and irreversible NNP across exec [S4]. No setuid/file-capability path, writable privileged helper or target-reachable privilege changes. NNP alone does not revoke current authority. Exact ordering/effective-state proof OPEN. Outside verification must bind stable child identity to actual exec.

FD/env: literal minimal environment, no loader injection/proxies/secrets. stdin null, stdout/stderr bounded pipes, all other descriptors including namespace/dir handles and setup channel closed before exec. Review close/unshare mechanism and last handshake FD closure; no verification-to-exec substitution window or target-controllable attestation. No policy listener FD in subject.

Lifecycle: explicit trusted PID namespace init/reaper separate from target. Stable child identity, actual wait status, parent-death containment, monotonic watchdog including cleanup; cross-UID signal permission, no surviving descendants/held namespace references, no reused-PID action. Subreaper alone insufficient. Original proposed 30s inclusive cleanup/64KiB aggregate capture, individual controls <=3s; exact resource/campaign/FD/memory/thread/scratch bounds OPEN. Disable core dumps. Unverified cleanup = EVIDENCE_GAP, stop; B1 receipt is not proof of this new path.

## 4. Seccomp and FreeRTOS compatibility

Retain original default KILL_PROCESS, native x86_64 ABI check/x32 rejection, immutable exact filter bytes installed before loader/subject, no runtime-learned additions. Seccomp status/filter count alone does not identify policy. Bind installation to actual child and reviewed bytes, corroborate through later separately authorized negative controls. Deny all network/Unix socket primitives, io_uring, namespace/privilege/process escapes; audit FD transfer, file and IPC interactions in minimal root. No policy broker. Exact syscall inventory OPEN [S5].

Pinned ESP-IDF 7101770dc6db2667b3c477cc31365dd1acd6db4e: [port.c L158–162](https://github.com/espressif/esp-idf/blob/7101770dc6db2667b3c477cc31365dd1acd6db4e/components/freertos/FreeRTOS-Kernel/portable/linux/port.c#L158-L162) calls pthread_create; [L436–437](https://github.com/espressif/esp-idf/blob/7101770dc6db2667b3c477cc31365dd1acd6db4e/components/freertos/FreeRTOS-Kernel/portable/linux/port.c#L436-L437) cancel/join. Direct source read, blob 436017b211302a8c1d7fc122146b2eaa73ad9f53. Original blanket clone/clone3 denial conflicts with thread lifecycle. BPF cannot dereference clone3 argument pointer [S5]; glibc documents ENOSYS fallback [S6]. Review thread-only auditable semantics, no general process/namespace creation. Narrow clone3 ENOSYS compatibility denial is a proposed exception ONLY, NOT APPROVED; it would require explicit policy/receipt delta, pinned libc/loader proof, and separate positive/negative controls. No broad ERRNO or clone allowance. STOP if compatible behavior cannot be established without approved exception.

## 5. Stage D control reconciliation

| Original requirement | Proposed delta / retained control | Remaining review/proof |
| --- | --- | --- |
| Immutable fixture/SDK/ELF/libs/guard/policy, outside supervisor | Preserve; new setup TCB | Exact executed bytes, immutable inputs, privilege scope |
| Rootless launcher/user namespace | Change launcher privilege mechanism only; retain userns | Parent map authority, identities, namespace ownership/LSM |
| Mount/net/PID/IPC/UTS | Preserve | Effective boundaries and teardown |
| No target privilege/FD/env leaks | Strengthen full ID/capability sets | Irreversible drop, stable exec, final FD closure |
| Default-deny filter/native ABI | Preserve | Exact bytecode and later SIGSYS controls |
| Blanket clone/clone3 denial | Proposed compatibility delta, NOT APPROVED | Thread-only proof, explicit exception or STOP |
| No attempted egress/alternate I/O | Preserve | Same-policy guarded controls and actual witness |
| Watchdog/capture/wait/cleanup | Preserve | Resource limits and cross-UID failure paths |
| Original bytes and six exact cases | Preserve | P2-C then separately authorized P2-D |
| No real network/hardware/TLS or L1/L2/L3 claim | Preserve | Stage-specific evidence only |

No weakening of original controls by inference. B2b must identify each accepted delta; user authority required before implementation/operation.

## 6. Proposed B2c diagnostic (NOT_ADMITTED)

After B2b accepted and separate admission, propose one bounded trusted-synthetic-only initialization diagnostic, exact main/workflow/fresh runner; candidate review, merge/Main CI and manual launch independently gated. Fix helper identity, mapping/ownership, permitted privilege scope, immutable inputs and resource/cleanup contract before implementation. Test initialization and nonprivileged marker only, effective namespace/mount/FD/env/identity/caps/NNP receipts as applicable. No subject ELF/SDK, final seccomp install, negative syscall, live traffic, global security edit, installation, retry or alternative. Cannot certify zero-egress or final guard. Missing prerequisite = PRE_EXEC_STOP; all agreed initialization receipts = INITIALIZATION_CAPABILITY_OBSERVED; identified safe refusal + complete evidence = BLOCKED_WITH_COMPLETE_RECEIPT; ambiguous error/timeout/overflow/identity mismatch/unverified cleanup = EVIDENCE_GAP. Retain bounded raw output, actual wait/signal, cleanup, exact source/manifest hashes, identity/ref/run/attempt/image and original ZIP for independent byte audit. Workflow success not capability PASS. Budget/authorization not granted.

## 7. B2b independent review gates

1. Privileged TCB, immutable inputs and least authority, including any retained cleanup role.
2. User namespace ownership/map/group order, dedicated nonroot IDs, no host root or runner mapping for target; actual runner feasibility unknown.
3. Minimal root/FD/env, final drop, stable pre-exec-to-exec identity and last setup channel.
4. PID init, parent death, cross-UID cleanup, stable PID and total watchdog.
5. Exact policy/ABI, FreeRTOS thread compatibility and clone3 exception decision (or STOP).
6. Original Stage D matrix completeness; B2c bounded synthetic-only scope and fail-closed evidence; no authority expansion.

Dot independent review of fixed revision then ChatGPT reconciliation; B2a remains Hot pending separate closure/admission. No implementation, sudo, policy edits, package installs, active probe, manual dispatch or SDK runtime in this stage.

## 8. References (mechanism evidence, not runner proof)

- S1 [GitHub hosted runners](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)
- S2 [Ubuntu 24.04 release notes](https://documentation.ubuntu.com/release-notes/24.04/)
- S3 [Linux user namespaces](https://man7.org/linux/man-pages/man7/user_namespaces.7.html)
- S4 [Linux capabilities](https://man7.org/linux/man-pages/man7/capabilities.7.html)
- S5 [Kernel seccomp BPF](https://docs.kernel.org/userspace-api/seccomp_filter.html)
- S6 [glibc upstream clone wrapper/fallback](https://sourceware.org/pipermail/glibc-cvs/2021q3/073721.html)

No external code copied, dependency adopted or runtime capability asserted from documentation.
