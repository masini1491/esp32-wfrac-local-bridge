# GATEA-D2 / P2-B2b — Security contract reconciliation

DRAFT / INDEPENDENT RE-REVIEW REQUIRED. No execution authority. Baseline 3e3ab75f27faf3295c3aafa3280d1503851173f3; B2a draft delivered, not security accepted. Original Stage D remains binding. B2c/B3/C/D/E Cold. Retain user namespace; no B1 retry, policy relaxation, or clone exception.

## Evidence

B2a CI 49534506211 job 152507154795 25/25 PASS, documentation only. B1 run 49516099338 job 152443041866 artifact 16865739390 reports UID mapping denial, exit 1/raw wait 256, complete capture and cleanup, rootless 1/1 consumed. Archive digest recorded in BACKLOG; distinguish local byte validation from remote supervisor reports. This revision does not perform a new original-byte audit. Exact LSM cause and alternative feasibility UNKNOWN.

## BF-01 — TCB and handoff

Proposed roles: ordinary CI coordinator C pins approved workflow/manifest and retains evidence, never elevates checkout code. External anchor A is the sole proposed privileged mapper/verifier/cleanup owner, in initial user namespace; no arbitrary commands, target-selected paths or PIDs. Trusted setup S enters fresh user and five other namespaces and creates separate init I and target gate T. I is direct parent/reaper of T. I/T fully downgraded before final role. A retains only independently approved phase-specific authority for mapping, observation, signal/reap and owned resource cleanup; exact helper and capability mask NOT_APPROVED. No broad root retention or CAP_SYS_ADMIN for convenience. Cross-UID CAP_KILL and protected-proc inspection authority must be explicitly reviewed; if unavailable STOP.

Freeze exact workflow/bootstrap/helper/loader/dependencies and synthetic marker, verify approved manifest independently of caller, stage immutable root-owned objects with no runner/subject write access; reject aliasing, mutable backing, hash-to-use substitution. No elevated repo script or dynamic dependency acquisition. A independently observes same stable child at authenticated barrier, validates actual credentials, caps, namespaces, root/mount, FD/env and limits; releases once to fixed trusted tail. Final control FD closes before exec; bind actual executed object to verified immutable bytes, not reopen mutable path. Descriptor-backed exec may require explicit setup-only FD exception, NOT_APPROVED; no general inherited FD exception. Exact last-FD observation and immutable exec handoff remain blockers until independently accepted. No target self-printed JSON as attestation. B2c static trusted marker only; later loader/libs require separate exact closure.

## BF-02 — Mapping and drop

Proposed U1 direct child of initial U0, trusted creator/owner verified in U0. Local setup UID/GID 0, init 1, target 2 map individually to three distinct dedicated nonzero host UID/GID pairs, length one each; no host root or runner identity, extra ranges or overlapping IDs. Numeric host assignments require verified availability and separate approval; no account policy edits. Five other namespaces owned by U1; verify owner relationship with nsfs, not just inode difference. A remains U0; no target ownership-derived authority in U0. Actual creation order and mapping feasibility UNKNOWN.

Clear inherited supplementary groups before creation; verify empty, then verify setgroups deny before one-time gid_map write. Deny does not clear inherited groups. Outside verify exact maps/owner/Groups and both local/host real/effective/saved/fs IDs. No unmapped or saved-root ambiguity. Single-threaded trusted drop must remove inheritable/ambient paths, lock reviewed securebits (no keep-caps or root regain), clear bounding while authorized, switch full IDs, clear remaining caps and set NNP. All five cap sets zero; empty groups; no setid/file-capable paths or namespace handles. Exact ordering and independent securebits evidence must be accepted before implementation. NNP alone does not revoke privilege. B2c initial trusted marker state is not proof against malicious namespace creation.

## BF-03 — Lifetime

A owns direct child I and stable handle; I owns T raw wait/reap, forwards receipt over trusted channel unavailable to T. A independently waits I and verifies all owned resources gone, closes namespace references and checks host mounts unchanged. Stable pidfd does not grant signal permission or wait-parent relationship. Approved ancestor signal authority must be demonstrated. I exits on A loss or independent deadline; PID namespace init exit terminates members. Parent-death signal if used must be re-established after credential change and race checked. Loss of A/I or missing T status is EVIDENCE_GAP, never infer raw wait from wrapper. VM disposal is last-resort containment, not cleanup proof. No elevated rescue retry.

Proposed B2c bounds: 30 s from first privileged attempt including 5 s cleanup reserve; no new setup after 25 s, outer job <=5 min; stdout+stderr <=64 KiB, each receipt <=64 KiB; core=0; sandbox <=2 single-threaded tasks (I/T), total owned <=3 including A; memory <=128 MiB, scratch <=1 MiB/32 inodes; setup <=16 FD/process, marker exactly 3. Exact private resource enforcement requires review and separate authority; no unlimited fallback. No new host-wide policy. These limits are not SDK sizing. Deadline, overflow, controller loss, signal denial, leftover task/reference/mount or uncertain cleanup => EVIDENCE_GAP. Identified safe refusal requires verified teardown. No marker release on failed prerequisite.

## BF-04 — Stage D reconciliation

| ID | Mandatory control | Stage |
| --- | --- | --- |
| D01 | Exact 5/5 fixture blobs, SDK pin 7101770dc6db2667b3c477cc31365dd1acd6db4e, build provenance, actual ELF64 x86-64 bytes/hash; missing/mismatch STOP, no automatic rebuild/download | B3/D |
| D02 | Exact immutable loader/libs/guard/profile/filter and actual executed object | B2c synthetic subset; B3/C/D full |
| D03 | Six distinct namespaces, ownership, private propagation, minimal pinned RO root, bounded scratch, no host home/workspace/proc/socket/credentials, route/interface/loopback checks | B2c then repeat |
| D04 | Outside actual child identity, full IDs/groups/caps/NNP, FD/env/mount/root and exact installed filter evidence; mode/count alone insufficient | B2c except final filter; B3/C/D full |
| D05 | Native architecture, x32/other ABI reject, unknown syscall KILL_PROCESS; complete exact pinned syscall inventory, no automatic learning | B3/C |
| D06 | Same-policy fresh guarded socket/Unix/socketpair/raw invalid-FD send/receive/connect, io_uring, process/namespace/privilege escape controls, actual SIGSYS not EPERM/EBADF/wrapper guess; audit FD/file routes | C |
| D07 | Missing/altered policy, unexpected FD/env, denied namespace => PRE_EXEC_STOP, no unguarded target or negative probe | C |
| D08 | Subject <=30s incl cleanup, control <=3s, <=64KiB raw output, finite resources, actual wait/signal/cleanup and original bytes | B2c subset; B3/C/D |
| D09 | All compulsory controls accepted before separate subject admission; exactly six unique scheme x witness PASS rows and total=6 passed=6 failed=0, genuine exit 0; extra/malformed/duplicate rows or blocked egress attempt = FIXTURE_FAIL | D |
| D10 | Explicit PRE_EXEC_STOP/GUARD_NEGATIVE_CONTROL_PASS/FIXTURE_PASS/FIXTURE_FAIL/NOT_RUN; no real network/hardware/TLS/physical close or L1/L2/L3 inference | E |

FreeRTOS pinned port.c L158–162 and L436–437 calls pthread_create/cancel/join. Keep original clone/clone3 denial. BPF cannot inspect clone3 pointer structure. ENOSYS fallback is a proposed policy exception only, not original SIGSYS PASS; requires exact libc/loader evidence, thread-only semantics, resource limits, positive/negative controls and explicit approval before guard acceptance. No exception or final filter in B2c.

## BF-05 — Diagnostic receipts

NOT_ADMITTED. Separate decisions for exact privileged helper/cleanup and immutable handoff, host identity/resource enforcement, candidate implementation, merge/Main CI, then one manual launch. One dispatch attempt 1; budget consumed at accepted dispatch even if preflight stops; active attempt flag separately set at first privilege entry. No retry or second privileged invocation. No SDK/subject ELF, final filter, negative syscall, live traffic, install, policy change or fallback.

R01 exact run/ref/workflow/attempt/image/kernel/architecture, monotonic times, fresh host identity/policy, manifest/bootstrap/helper/marker/dependency hashes and actual object identity.
R02 dispatch/attempt flags, preflight, ordered phases and exact denial, stable A/S/I/T identity, parent relations, maps/owners/groups and verified transitions.
R03 actual outside effective root/mount/net/FD/env/limits and IDs/all five caps/securebits/NNP, gate release and final channel closure. Final filter NOT_RUN by scope.
R04 genuine marker wait, I/A exit/reap, kill authority/attempt, owned tasks/refs/mounts/staging/cgroup teardown, host mount unchanged, timeout/overflow/budget.
R05 bounded raw captures, structured receipts, exact safe member names/lengths/hashes, artifact ID/ZIP digest and independent original-byte audit tied to logs.

All groups mandatory; unentered phase explicitly NOT_RUN with reason and no-spawn proof, not omitted. Unsafe/missing evidence or cleanup uncertainty overrides all statuses => EVIDENCE_GAP. PRE_EXEC_STOP only before active entry with complete evidence. After entry exact safe refusal and verified cleanup => BLOCKED_WITH_COMPLETE_RECEIPT. Only all mandatory successful receipts, genuine marker/init normal exits, bounded cleanup and original-byte audit => INITIALIZATION_CAPABILITY_OBSERVED. Workflow green alone is insufficient; no zero-egress/guard claim.

## Review and references

BF-01–05 proposed, NOT independently resolved. Request Dot fixed-version re-review. B2b stays Hot; B2c remains Cold. Exact privilege scope, mapping allocation, drop/exec ordering and resource mechanism remain open; no user namespace omission or clone exception approved. Original Stage D: evidence/inbox/gatea-d2-stageD-zero-egress-enforcement-design-20261030.md L17–51; B2a fixed draft L25–73. Linux mechanism references: https://man7.org/linux/man-pages/man7/user_namespaces.7.html ; https://man7.org/linux/man-pages/man7/capabilities.7.html ; https://man7.org/linux/man-pages/man2/pidfd_send_signal.2.html ; https://man7.org/linux/man-pages/man7/pid_namespaces.7.html ; https://man7.org/linux/man-pages/man2/PR_SET_PDEATHSIG.2const.html ; https://docs.kernel.org/userspace-api/seccomp_filter.html ; https://docs.kernel.org/admin-guide/cgroup-v2.html . No capability inferred from documentation.
