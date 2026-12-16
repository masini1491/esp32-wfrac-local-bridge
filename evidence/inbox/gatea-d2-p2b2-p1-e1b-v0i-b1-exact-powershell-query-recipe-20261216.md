# GATEA-D2 / P2-B2-P1 — E1-B V0-I-B1 exact PowerShell query recipe, draft 2

DESIGN ONLY / REVISED FOR DUAL REVIEW / DO NOT RUN. Draft 1 CHANGES REQUIRED / B1 NOT READY; user authorized recording review divergence and preparing Draft 2 only. Base 362e17b89a87949706c0b83b75ad2afb5aa249a0; Playbook 2e6e493a6cec9dc777413ba7da8af233d8a98f85. No Registry, filesystem, Parser, PowerShell execution, new external research, test or diagnostic attempt. I-B1/B2/B3 NOT_ADMITTED, V0 exact-route freeze INCOMPLETE / BLOCKED.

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
