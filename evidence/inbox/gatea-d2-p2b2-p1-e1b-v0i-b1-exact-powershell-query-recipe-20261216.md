# GATEA-D2 / P2-B2-P1 — E1-B V0-I-B1 exact PowerShell query recipe, draft 2

DRAFT 2 REVIEWED / CHANGES REQUIRED; STATUS-ONLY I-B1 PARKED / NOT_ADMITTED / NOT RUN. User authorized second-round review reconciliation, parking this candidate and reuse of existing evidence only. Fixed reviewed Draft 2 d4daa2a6a2850a28845f09067d2b6e9db9a6bf1f, blob cd1b5ce2201b7e7253f0ed78a0f25084a140189c; parent 362e17b89a87949706c0b83b75ad2afb5aa249a0; Playbook 2e6e493a6cec9dc777413ba7da8af233d8a98f85. Sections 1–5 preserve the historical candidate design (not current execution authority); section 6 records current disposition. No Draft 3, new inventory, Parser, PowerShell execution, new research or diagnostic attempt. I-B1/B2/B3 NOT_ADMITTED; V0 exact-route freeze INCOMPLETE / BLOCKED.

## 1. Fixed authority and dual review reconciliation

[Draft 1](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/362e17b89a87949706c0b83b75ad2afb5aa249a0/evidence/inbox/gatea-d2-p2b2-p1-e1b-v0i-b1-exact-powershell-query-recipe-20261216.md) blob 13c16a59222df124da967a8bbcd626b120ac6d70, parent 68a2be0cc1491653ad83d7646f6ddca044647f5a, [CI 49712539536](https://github.com/masini1491/esp32-wfrac-local-bridge/actions/runs/49712539536) success (document validation only). ChatGPT retrieved both complete Gmail review replies at 2026-12-16 11:51:04 (Dot) and 11:51:40 (Gemini), Asia/Taipei; both specify the same full revision and comparison, both report independent static review. Dot 2 BF / 2 NF, CHANGES REQUIRED / NOT READY; Gemini 0 BF / 3 NF, design ACCEPTED / execution approval eligible subject to conditions. Retain divergence, not consensus acceptance. Independence and review activities are reported, not independently reconstructed. No private mailbox data, full messages or host evidence persisted.

| Integrated finding | Source and disposition in this candidate (not yet independently accepted) |
| --- | --- |
| BF-01 publication before final STOP | Dot BF-01 / Gemini NF-B1R-01. Remove all intentional outer-scope raw root retention, global publication and cleanup; no root export, on success or failure. See sections 2–4. |
| BF-02 collision/default settings | Dot BF-02 / Gemini NF-B1R-02. Remove Get-Variable/New-Variable and their collision/Force path entirely; no cmdlets; explicit child-scope preferences and refusal on nonempty default parameters or unsupported context. Manual trust precondition remains. |
| NF-01 provisional receipt | Dot NF-01. Exact eighth-row contract, approved commit/blob and total normalized bytes; no machine PASS. |
| NF-02 sampled drift | Dot NF-02. Compare sampled wall instants, no claim exhaustive anomaly detection or atomic Registry snapshot; no extra reads. |
| NF-03 ordinary context / logging | Gemini NF-B1R-03. Manual ordinary context and logging/trust declaration; no elevation probe, no claim machine validated privilege or logging. Explicit child-scope-only state and residual UNKNOWN. |

Both reviewers accept the fixed Registry allowlist direction, bounded attempts, type checks, Dispose structure and manual-not-hard 30 s deadline. No source budget reopening. All previous residual UNKNOWN remain. This revision is a proposed stricter design, not proof of BF resolution; separate review and explicit authorization required.

## 2. Narrowed result and preconditions

[Fixed accepted API/field design](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/68a2be0cc1491653ad83d7646f6ddca044647f5a/evidence/inbox/gatea-d2-p2b2-p1-e1b-v0r-research-and-v0i-a-reconciliation-20261216.md#L13-L26). Exact reads unchanged: Registry64 HKLM SOFTWARE/Microsoft/Windows NT/CurrentVersion, CurrentBuildNumber and UBR; Registry32 HKLM SOFTWARE/Microsoft/Windows Kits/Installed Roots, KitsRoot10. No alternate view, VS lookup, path expansion/following, directory/file/hash, dependencies addition or fallback. Read-only OpenSubKey, named GetValue with DoNotExpandEnvironmentNames. GetValue can allocate before length/type check; no preallocation cap proved.

Design choice (narrowing): B1 now returns SDK-value presence/type/length status only, not literal root discovery. No raw value intentionally published, displayed, persisted, copied to outer scope or returned; transient local reference nulled in inner and outer finally. No guarantee of physical memory erasure, absence from debugger/logs/error records, or cleanup on external interruption. Do not inspect/clear unrelated existing variables, error history or records. In particular the former WfracB1SdkRootLocal is neither queried nor touched. This removes intentional retention and collision/publication paths; also loses the ability to recover exact root from this receipt. Do not mislabel PRESENT_UNREVIEWED as root identity, usable path or full discovery. Use already-held user-confirmed root evidence if sufficient; otherwise STOP before B2 and request a separate reviewed minimal acquisition/retention proposal within remaining aggregate budget, never repeat B1 automatically or reset budget. Reviewers/user must decide if status-only inventory is useful enough before any B1 approval; if not, skip B1 and replan, not broaden silently. This is deliberate narrower design for review, not an executed policy change.

Future operator only in existing trusted ordinary unelevated PowerShell 7 Core Windows x64 process; manually confirm exact approved commit/blob, remaining budget, no active Transcript/debug/tracing, no known custom logging hooks, breakpoints, untrusted profiles/modules/type/format interception or inherited AllScope/read-only/constant variable conflicts with recipe names or preference assignments; no downstream pipeline/redirection or extra host acquisition. If cannot establish trusted compatible context, STOP before paste. No new shell, module import/install, script file, dynamic code, external process, privilege check probe, execution of returned data or changing logging/security settings. LanguageMode FullLanguage required, never change it. Ordinary privilege and actual logging not machine-verified. Literal child scope sets ErrorActionPreference Stop and PSModuleAutoLoadingPreference None locally; checks resulting values and rejects nonempty/non-dictionary PSDefaultParameterValues before any registry read. No cmdlets or alias/name-resolved helper commands; scriptblock literals invoked directly, .NET and PowerShell language only. No global variable or outer preference mutation intended. Local assignments, built-in error history, internal runtime behavior and logs are not guaranteed side-effect-free. Setup exception before receipt => no valid receipt, STOP/no retry. Trusted nonintercepted language/runtime and variable scope assumptions remain prerequisites, not established facts. If review finds inability to establish them without further verification, propose separate minimum validation, not execution.

## 3. Cumulative limits, receipt and terminal decision

Single B1 only; two base-open attempts, two subkey-open attempts, three GetValue attempts; zero intended directory/file/hash reads. Original cumulative I-B caps and 30 s manual B1 budget unchanged (including preparation, cleanup, receipt assembly/verification and manual reporting). 20 s sampled pre-operation guard and final guard before result assembly, nominal margin not OS cancellation. Check sampled backward wall instants and elapsed; no guarantee of detecting all clock changes/suspension or stopping blocked calls. No new reads after any observed STOP; cleanup attempts remain necessary, not permission for retry. If interruption, delayed result, assembly/output failure, ambiguous or incomplete evidence, no PASS; no assertion of raw erasure or handle cleanup not observed. Actual total time is operator evidence, not the sampled elapsed field. If source changes are observed STOP; one read per value, no proof of simultaneous snapshot or absence of undetected drift.

Seven fixed sanitized machine rows, last row machine=PROVISIONAL even with stop=NONE. LF normalized UTF-8 count includes conceptual terminal LF; <=3500 bytes, fixed four-digit substitution; no raw path, error text, private context dump or host ID. No command to calculate eighth row authorized. Operator must append precisely one sanitized row using the format below (one line, ASCII tokens, no whitespace within values except fixed separators; approved_sha and approved_blob exact lowercase 40 hex, manual_elapsed_ms integer actual measured including full operation or UNKNOWN, total_utf8_lf_bytes four decimal digits computed with placeholder 0000 and final LF, total_rows=8). If unable to establish counts or complete receipt within time/size, mark UNKNOWN/STOP in separate minimal status report, not PASS or fabricated number. Never rerun to reconstruct. Operator manually confirms no unexpected output, normal return, actual ordinary context/trusted session/logging conditions, exact authorized source, full elapsed, and total size <=4096. If any mismatch or unknown => STOP or EVIDENCE_GAP, no follow-up. The eighth-row format is a design contract for independent review; no additional counting command is admitted. Final disposition OBSERVATIONS_ONLY requires all conditions, machine stop NONE, cleanup OK, 2/2/3 attempted calls and 4/4 successful disposal attempts, all three expected field statuses, complete receipt, verified full elapsed <30 s and bounded output. It never admits B2 or claims literal root identity/toolchain READY. Use STOP for known failure and EVIDENCE_GAP for missing/uncertain evidence. Final review may reject operator disposition. Machine result does not claim actual operator attestation.

```text
approved_sha=HEX40; approved_blob=HEX40; ordinary=YES|NO|UNKNOWN; trusted_session=YES|NO|UNKNOWN; logging_precondition=YES|NO|UNKNOWN; normal_return=YES|NO|UNKNOWN; manual_elapsed_ms=INTEGER|UNKNOWN; total_rows=8; total_utf8_lf_bytes=0000; final=OBSERVATIONS_ONLY|STOP|EVIDENCE_GAP
```

Replace tokens with one actual value each (including computed four-digit byte count); not literal alternatives. If budget or receipt incomplete, do not claim exact total. No raw console or history. Full operator budget and exact provenance not measured by machine. No new authorization for user to run the following.

## 4. Literal interactive sequence — review only

Future user may paste once as an entire block only after independent review and separate explicit approval. No parser/runtime validation performed, no split or selective replay. No automatic retries or substitute commands. The candidate uses direct scriptblock invocation instead of name-resolved cmdlets and fully qualified CLR names where applicable. Reviewer to examine setup/refusal and child-scope semantics, including inherited session settings and exception/interruption paths.

```powershell
& {
    # Review candidate only. No raw root output or outer-scope retention.
    $ErrorActionPreference = 'Stop'
    $PSModuleAutoLoadingPreference = 'None'
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $start = [System.DateTimeOffset]::Now
    $s = @{
        stop = 'NONE'; cleanup = 'OK'; context = 'UNCONFIRMED'
        build = 'NOT_READ'; ubr = 'NOT_READ'; sdk = 'NOT_READ'
        buildValue = '-'; ubrValue = '-'; field = 'NONE'
        baseCalls = 0; keyCalls = 0; valueCalls = 0
        disposeAttempts = 0; disposeOK = 0; lastWall = $start
    }
    $root = $null
    $stop = {
        param([string]$reason)
        $s.stop = $reason
        throw [System.InvalidOperationException]::new('B1_STOP')
    }
    $guard = {
        $now = [System.DateTimeOffset]::Now
        if ($now -lt $s.lastWall -or $now -lt $start) {
            & $stop 'CLOCK_ANOMALY'
        }
        $s.lastWall = $now
        if ($sw.Elapsed.TotalSeconds -ge 20 -or
            ($now - $start).TotalSeconds -ge 20) {
            & $stop 'LIMIT_REACHED'
        }
    }
    $dispose = {
        param($key)
        if ($null -ne $key) {
            $s.disposeAttempts++
            try {
                $key.Dispose()
                $s.disposeOK++
            } catch {
                $s.cleanup = 'DISPOSE_ERROR'
            }
        }
    }
    try {
        if (-not $IsWindows -or
            $PSVersionTable.PSEdition -cne 'Core' -or
            $PSVersionTable.PSVersion.Major -ne 7 -or
            -not [System.Environment]::Is64BitOperatingSystem -or
            -not [System.Environment]::Is64BitProcess -or
            [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne
                [System.Runtime.InteropServices.Architecture]::X64 -or
            [System.Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne
                [System.Runtime.InteropServices.Architecture]::X64) {
            & $stop 'CONTEXT_MISMATCH'
        }
        if ($ExecutionContext.SessionState.LanguageMode -ne
                [System.Management.Automation.PSLanguageMode]::FullLanguage -or
            $ErrorActionPreference -ne [System.Management.Automation.ActionPreference]::Stop -or
            $PSModuleAutoLoadingPreference -cne 'None' -or
            $PSDefaultParameterValues -isnot [System.Collections.IDictionary] -or
            $PSDefaultParameterValues.Count -ne 0) {
            & $stop 'SESSION_SETTINGS_UNACCEPTED'
        }
        $s.context = 'PS7_CORE_X64_SETTINGS_CHECKED'

        $h = $null
        $k = $null
        try {
            $s.field = 'build'
            & $guard
            $s.baseCalls++
            $h = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
                [Microsoft.Win32.RegistryHive]::LocalMachine,
                [Microsoft.Win32.RegistryView]::Registry64)
            & $guard
            $s.keyCalls++
            $k = $h.OpenSubKey('SOFTWARE\Microsoft\Windows NT\CurrentVersion', $false)
            if ($null -eq $k) {
                $s.build = 'NOT_FOUND_IN_APPROVED_SCOPE'
                & $stop 'OS_KEY_NOT_FOUND'
            }
            & $guard
            $s.valueCalls++
            $v = $k.GetValue('CurrentBuildNumber', $null,
                [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
            if ($null -eq $v) {
                $s.build = 'NOT_FOUND_IN_APPROVED_SCOPE'
                & $stop 'BUILD_NOT_FOUND'
            }
            if ($v -isnot [string] -or $v.Length -gt 10 -or
                $v -cnotmatch '\A[0-9]{1,10}\z') {
                $s.build = 'INVALID_TYPE_OR_VALUE'
                & $stop 'BUILD_INVALID'
            }
            $s.buildValue = $v
            if ($v -cne '26200') {
                $s.build = 'DRIFT'
                & $stop 'BUILD_DRIFT'
            }
            $s.build = 'OBSERVED'
            $s.field = 'ubr'
            & $guard
            $s.valueCalls++
            $v = $k.GetValue('UBR', $null,
                [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
            if ($null -eq $v) {
                $s.ubr = 'NOT_FOUND_IN_APPROVED_SCOPE'
                & $stop 'UBR_NOT_FOUND'
            }
            if ($v -isnot [int] -or $v -lt 0) {
                $s.ubr = 'INVALID_TYPE_OR_VALUE'
                & $stop 'UBR_INVALID'
            }
            $s.ubrValue = $v.ToString([System.Globalization.CultureInfo]::InvariantCulture)
            $s.ubr = 'OBSERVED'
        } finally {
            try { & $dispose $k }
            finally { & $dispose $h }
        }
        if ($s.cleanup -ne 'OK') { & $stop 'DISPOSE_ERROR' }

        $h = $null
        $k = $null
        try {
            $s.field = 'sdk'
            & $guard
            $s.baseCalls++
            $h = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
                [Microsoft.Win32.RegistryHive]::LocalMachine,
                [Microsoft.Win32.RegistryView]::Registry32)
            & $guard
            $s.keyCalls++
            $k = $h.OpenSubKey('SOFTWARE\Microsoft\Windows Kits\Installed Roots', $false)
            if ($null -eq $k) {
                $s.sdk = 'NOT_FOUND_IN_APPROVED_SCOPE'
                & $stop 'SDK_KEY_NOT_FOUND'
            }
            & $guard
            $s.valueCalls++
            $root = $k.GetValue('KitsRoot10', $null,
                [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
            if ($null -eq $root) {
                $s.sdk = 'NOT_FOUND_IN_APPROVED_SCOPE'
                & $stop 'SDK_VALUE_NOT_FOUND'
            }
            if ($root -isnot [string] -or $root.Length -gt 1024 -or
                [string]::IsNullOrWhiteSpace($root)) {
                $s.sdk = 'INVALID_TYPE_OR_VALUE'
                & $stop 'SDK_VALUE_INVALID'
            }
            $s.sdk = 'PRESENT_UNREVIEWED'
        } finally {
            try { $root = $null }
            finally {
                try { & $dispose $k }
                finally { & $dispose $h }
            }
        }
        if ($s.cleanup -ne 'OK') { & $stop 'DISPOSE_ERROR' }
        & $guard
        $s.field = 'NONE'
    } catch {
        if ($s.stop -eq 'NONE') {
            $category = 'READ_OR_LOCAL_ERROR'
            $e = $_.Exception
            for ($j = 0; $j -lt 4 -and $null -ne $e; $j++) {
                if ($e -is [System.UnauthorizedAccessException] -or
                    $e -is [System.Security.SecurityException]) {
                    $category = 'ACCESS_DENIED'
                    break
                }
                $e = $e.InnerException
            }
            $s.stop = $category
            if ($s.field -ne 'NONE' -and $s[$s.field] -eq 'NOT_READ') {
                $s[$s.field] = $category
            }
        }
    } finally {
        $root = $null
        $end = [System.DateTimeOffset]::Now
        $elapsed = $sw.Elapsed.TotalMilliseconds
        $wallElapsed = ($end - $start).TotalSeconds
        if (($end -lt $s.lastWall -or $wallElapsed -lt 0) -and $s.stop -eq 'NONE') {
            $s.stop = 'CLOCK_ANOMALY'
        }
        if (($elapsed -ge 30000 -or $wallElapsed -ge 30) -and $s.stop -eq 'NONE') {
            $s.stop = 'LIMIT_REACHED'
        }
        if ($s.cleanup -ne 'OK' -and $s.stop -eq 'NONE') {
            $s.stop = 'DISPOSE_ERROR'
        }
        if ($s.stop -eq 'NONE' -and (
            $s.context -ne 'PS7_CORE_X64_SETTINGS_CHECKED' -or
            $s.build -ne 'OBSERVED' -or $s.ubr -ne 'OBSERVED' -or
            $s.sdk -ne 'PRESENT_UNREVIEWED' -or
            $s.baseCalls -ne 2 -or $s.keyCalls -ne 2 -or
            $s.valueCalls -ne 3 -or $s.disposeAttempts -ne 4 -or
            $s.disposeOK -ne 4)) {
            $s.stop = 'INCOMPLETE'
        }
        $stamp = $end.ToString('o', [System.Globalization.CultureInfo]::InvariantCulture)
        $ms = $elapsed.ToString('F0', [System.Globalization.CultureInfo]::InvariantCulture)
        $lines = @(
            'repo=masini1491/esp32-wfrac-local-bridge; base=362e17b89a87949706c0b83b75ad2afb5aa249a0; recipe=B1-EXACT-D2'
            "operator=USER; context=$($s.context); observation=$stamp"
            "CurrentBuildNumber=$($s.build); value=$($s.buildValue)"
            "UBR=$($s.ubr); value=$($s.ubrValue)"
            "KitsRoot10=$($s.sdk); root_export=NONE_BY_DESIGN; erasure=NOT_ASSERTED"
            "base_calls=$($s.baseCalls); key_calls=$($s.keyCalls); value_calls=$($s.valueCalls); dispose_attempts=$($s.disposeAttempts); dispose_ok=$($s.disposeOK); directories=0; files=0; hash_bytes=0; sampled_elapsed_ms=$ms"
            "machine=PROVISIONAL; stop=$($s.stop); cleanup=$($s.cleanup); receipt_rows=7; receipt_utf8_lf_bytes=0000"
        )
        $body = [string]::Join([string][char]10, $lines) + [char]10
        $bytes = [System.Text.Encoding]::UTF8.GetByteCount($body)
        if ($bytes -le 3500) {
            $body = $body.Replace('receipt_utf8_lf_bytes=0000',
                ('receipt_utf8_lf_bytes=' + $bytes.ToString('D4', [System.Globalization.CultureInfo]::InvariantCulture)))
            $body.TrimEnd([char]10)
        } else {
            'STOP: RECEIPT_LIMIT; no complete receipt; no retry.'
        }
    }
}
```

## 5. Residual UNKNOWN and independent review

Check BF-01 removal of root export/retention and explicit status-only usefulness tradeoff, BF-02 elimination of collision/default parameter paths plus session trust/setup gates; check actual PowerShell grammar/binding by static inspection only. Do not infer physical erasure or safe logging. Check NF-01 eighth row/provisional classification, NF-02 observed-only clock/drift, NF-03 manual privilege/trust/logging and local preferences. Inspect exact fixed reads, pre-read stop, partial failures/disposal, no external operations/implicit scope expansion, unchanged cumulative budget, no fabricated receipt. If static review insufficient, propose separately bounded Parser or synthetic runtime validation with no actual inventory, not execute now. No additional public-source acquisition, parser execution, host reads, mutation, tests or workflow dispatch by reviewer.

Actual Parser/runtime acceptance, scope/setting interactions, error/logging/interruption, allocation and handle release, exact registry values/toolchain provenance all UNKNOWN. Original V0/NF-03–07 control, causal/observer, wall-clock/hard aggregate, fixture/first-parser and ZIP handoff/verifier gaps unchanged. Original V0 12/12 and R 8/8 (3/3/2) exhausted. V0 exact-route INCOMPLETE/BLOCKED; I-B1/B2/B3, V1–V5/E2–E5/B2c NOT_ADMITTED; E1 B NOT APPROVED; P2-A/B1/P0 1/1 consumed, WSL A3 0/1; Hot EMPTY, Stage 3 PARKED/BLOCKED, Gate A PENDING/UNPROVEN, Gate B HOLD, library PRESERVED. No new budget. Distinguish Draft 2 design acceptance, actual B1 approval eligibility, actual execution and downstream admission.

## 6. Second independent review reconciliation and status-only route parking

Fixed reviewed Draft 2 d4daa2a6a2850a28845f09067d2b6e9db9a6bf1f, blob cd1b5ce2201b7e7253f0ed78a0f25084a140189c, parent 362e17b89a87949706c0b83b75ad2afb5aa249a0; [fixed candidate](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/d4daa2a6a2850a28845f09067d2b6e9db9a6bf1f/evidence/inbox/gatea-d2-p2b2-p1-e1b-v0i-b1-exact-powershell-query-recipe-20261216.md); [CI 49714811683](https://github.com/masini1491/esp32-wfrac-local-bridge/actions/runs/49714811683) success (document validation only). ChatGPT retrieved both full Gmail review replies in this conversation (Gemini received 2026-12-16 12:06:48, Dot 12:11:02 Asia/Taipei); both name identical fixed and comparison SHAs and candidate blob, report two changed paths and Hot EMPTY, and state independent static review without reading the other review. Independence and their review actions are reported, not independently reconstructed. Preserve sanitized dispositions only, not mailbox identifiers, full messages or host data. Dot: BF-01 resolved in original scope, BF-02 partially resolved and BF-03 new, two active BF/four NF, CHANGES REQUIRED / NOT READY. Gemini: zero BF/four NF, design ACCEPTED with conditions, CONDITIONALLY ELIGIBLE for status-only use only subject to receipt clarification and separate approval. Do not merge into consensus design acceptance. Integrated decision adopts stricter Dot classification; both agree status-only does not unblock B2 and recommend skipping it if no sufficient root evidence and the aim is B2.

| Finding | Integrated disposition / required treatment if this candidate is ever reconsidered |
| --- | --- |
| BF-01 / Gemini prior NF-B1R-01 | RESOLVED for original deliberate global publication, not proof of erasure, interruption safety, or absence of inherited-scope effects. |
| BF-02 / Gemini NF-D2-02 | PARTIALLY_RESOLVED / OPEN. Cmdlet collision/Force path removed; L23–25, L44–57, L86–105 of fixed Draft 2: preference and state assignments precede checks; inherited AllScope/ReadOnly/Constant, language restriction and pre-try setup remain unresolved. Require evidence-backed compatible ordinary session before any state mutation or read; do not infer from later attestation. |
| BF-03 / Gemini NF-D2-01 | NEW / OPEN. L27–37, L223–263: eighth row must report total elapsed including its own assembly/check/report; cannot pre-attest future completion. Exact byte count and time-field changes compound practical burden. Define observable terminal boundary and independent receipt verification under unchanged budget, or seek separately reviewed explicit budget contract revision; no implicit exclusion of reporting time, counting command or extra operation. |
| NF-01 | PARTIALLY_RESOLVED: provisional seven-row receipt and eighth-row provenance structure improved, but final elapsed/size validation blocked by BF-03. Actual approved SHA/blob and exact source must match, not merely base or copied identifier. |
| NF-02 | DOCUMENT_LEVEL_ADDRESSED: sampled clock anomaly/drift only, no hard cancellation or atomic Registry snapshot. No additional reads to infer consistency. |
| NF-03 | OPEN prerequisite / UNKNOWN: actual ordinary unelevated context, compatible scope and logging, debugger/interception assumptions not machine established; see BF-02. No raw console/error/history disclosure or unrelated cleanup. |
| NF-04 (Dot new) | OPEN if revisited: distinguish null subkey from no usable value returned by API; null does not establish absence; returned .NET type not independently verified registry value kind. No additional registry calls for disambiguation. |
| Gemini NF-D2-03 | Material utility limitation: status-only does not supply root; skip unless independent build/UBR/status decision warrants a separately reviewed read. |
| Gemini NF-D2-04 | Parser/binding/runtime UNKNOWN; optional UTC receipt minimization if reviewed later. Existing timestamp offset requirement not silently changed. |

User approved parking Status-only B1, not executing/revising it. Original I-B1 read attempt has not been used in the admitted work record; do not treat the older P2-B1 1/1 diagnostic ledger as this I-B1. No automatic repeat, replacement route, root retention, standard path assumption, Parser/synthetic validation or new research. No Draft 3. The old candidate remains non-executable historical material, no design closure or execution approval implied.

### 6.1 Reuse-only evidence reconciliation

Read fixed E1-A sanitized observation [dccc91ca L9–13](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/dccc91ca4854d0bad958893fe1fea6781d8e6c3a/evidence/inbox/gatea-d2-p2b2-p1-e1-provisioning-proposal-20261216.md#L9-L13), current [I-A reconciliation L9–26](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/d4daa2a6a2850a28845f09067d2b6e9db9a6bf1f/evidence/inbox/gatea-d2-p2b2-p1-e1b-v0r-research-and-v0i-a-reconciliation-20261216.md#L9-L26), and [I/B proposal](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/d4daa2a6a2850a28845f09067d2b6e9db9a6bf1f/evidence/inbox/gatea-d2-p2b2-p1-e1b-v0i-v0r-minimal-inventory-research-proposal-20261216.md) sections 2–4 and NF-06/07 closure. Reuse source provenance and prior review acceptance, not a new host observation. Coverage is limited to these scoped records and current-chat evidence; not a whole-repo or private-host absence claim. No extra I-A host inventory/pass or repeated field reads.

| Decision field | Existing evidence / minimum outstanding prerequisite |
| --- | --- |
| OS/context | User-supplied 2026-12-16 08:10 Asia/Taipei historical Win11 Pro x64 build 26200, PS 7.7.0 Core and resource/feature observations. No fresh UBR, actual session trust, host state or toolchain READY established. No independent current decision requiring build/UBR refresh identified in this reconciliation; retain UNKNOWN, not a B2 root substitute. |
| SDK root | No sufficient literal user-confirmed trusted local SDK root in scoped evidence. Minimum input: already-held exact root and provenance, source/observation age and user-local confirmation; keep literal path private. If not available, separately propose the minimum safe root-information acquisition/custody route; do not run parked candidate or assume standard path. |
| SDK version | Exact selected version not established. Reuse existing trustworthy version evidence if sufficient; otherwise B2 can only be a separately approved bounded direct Include version-folder listing on one established literal trusted SDK root, with ambiguity/truncation STOP and no silent newest selection. |
| VS/MSVC | No sufficient trusted VS/toolset root or exact version in scoped records. Existing user-held installation evidence preferred; if insufficient, separate exact named discovery route, no VS version guess, vswhere, alternate view, broad scan or auto-install. Later VC/Tools/MSVC immediate-version listing only if needed on separately approved known root. |
| Safe B2 access | Before any read: exact locally approved root/ancestors, local volume and literal target, no unapproved junction/symlink/reparse, UNC/removable or ADS; bounded enumeration method and trusted session, operator, time/count/receipt and stop rule independently reviewed. Root string or alias alone does not establish path trust or authorize following. B2 remains NOT_ADMITTED even if user already knows a root. |
| B3 | Exact selected version/tool paths, named regular file allowlist, safe stable metadata/hash method and separate approval; no compiler/linker execution, PE or Authenticode authenticity claim from path alone. New Mincore.lib/realtimeapiset.h candidates not admitted. |

First ask only whether already-held sufficient SDK root/version and VS/MSVC root/version evidence exists, with source/age, not for a new inspection or raw private path disclosure. If yes, reconcile the supplied sanitized evidence and user-local custody; omit unnecessary discovery, then seek separate review of exact B2 or B3 recipe as applicable. If no or uncertain, stop and request separate authority to design only a minimal acquisition/custody proposal (SDK-first if it serves the next decision); do not collect merely because a field is UNKNOWN. A constant-path match is not proof of existence, trusted ancestors or safe access; not selected here. No new execution proposal or commands in this closure.

### 6.2 Budget and gate disposition

I-B original cumulative proposed ceiling remains one pass, 3 named keys / 8 values, 2 known roots / 16 immediate entries each, 16 named files / 64 MiB per file / 256 MiB aggregate actual hash reads, 24 KiB / 40 rows, 120 s manual elapsed including preparation/reads/sanitization, separate bounded metadata/path-validation overhead. Status-only B1 candidate subcap 2 keys/3 values, 30 s, 4 KiB/8 rows, zero directories/files/hash; not consumed, not an independent replenishable allocation. No automatic transfer of unused sub-budget or change of original total, and no execution authority from unused capacity; any successor requires reviewed exact accounting and explicit approval. Original V0 12/12 and V0-R 8/8 (3/3/2) exhausted; P2-A/B1/P0 1/1 consumed, WSL A3 0/1 unchanged. All Parser/runtime, actual host identity, trusted session, allocation/cleanup and prior NF-03–07 control/causality/observer, hard deadline/aggregate, fixture/first-parser/ZIP handoff/verifier gaps retained. I-A/R historical/document closures unchanged; B1 parked, I-B1/B2/B3, V1–V5/E2–E5/B2c NOT_ADMITTED; E1 B NOT APPROVED; V0 exact-route freeze INCOMPLETE/BLOCKED. Hot EMPTY, Stage 3 PARKED/BLOCKED, Gate A PENDING/UNPROVEN, Gate B HOLD, library PRESERVED. No new diagnostic budget or workflow dispatch.
