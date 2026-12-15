# API envelope / discovery

## V2 選版與命令差異

**PROJECT_POLICY / INFERRED**：opt-in profiled verifier 由 caller 明確排程一次已確認 scheme 的寫入與有界讀回。寫入派送前撤銷 profile 寫入資格；成功讀回需 HTTP 200、result 0、精確 airconId 與雙 CRC。UNKNOWN 可用於觀測，寫入仍須已知 profile。RuntimeOrchestrator 的顯式 profiled mode 由 caller 驅動 step，先 bootstrap，再獨立 poll，確認 baseline、generation 與 scheme 後才可寫入。

**PROJECT_POLICY / INFERRED**：portable per-device binding 將 caller 關聯的同 endpoint bootstrap 與 CRC 有效 status 用於 build-only request admission。獨立的 opt-in verifier 可由 caller 明確派送一次寫入並排程讀回，caller 負責序列化及 response 關聯。UNKNOWN 不可建立寫入，V2 必須先取得 bootstrap MAC。此關聯不提供 authentication 或實體致動證據；R4-C 已整合 portable opt-in runtime。正式產品接線、註冊與硬體驗證仍待後續階段。

**CONFIRMED_UPSTREAM**：R3-B opt-in status parser 採用 `getAirconStat.contents.firmType`、`wireless.firmVer` 與 `mcu.firmVer`；其中 mcu 可缺失。**PROJECT_POLICY / INFERRED**：認得的欄位型別與重複鍵嚴格拒絕，兩個 CRC 均有效後才從 RECEIVE state 取得 raw model 並交給 R2 policy。legacy parser 行為不變。來源及 §2.5 與 §2.8 的位置衝突見 [source dossier](../sources/mitsubishi-wf-rac-integration.md#account-management-v2)。parser 不處理 result gating、取得 MAC 或 caller 綁定，也不代表硬體接受。

[V2 來源與限制](../sources/mitsubishi-wf-rac-integration.md#account-management-v2)。**CONFIRMED_UPSTREAM** 的 App 衍生規則以每台裝置判斷。原始 model number 3（ZT）只看 wireless ≥ 40，其他機型看 MCU 140–199 或 220–299（含端點）。保留原始版本字串、firmType 與機型脈絡。pywfrac 對選用版本無法轉為數字時回退 V1，機型缺失會走 MCU 分支。

**PROJECT_POLICY / INFERRED**：portable 型別化 policy 僅對已知 branch、raw model 及有效選用版本作判斷。缺失、未知、格式錯誤或與上游報告 V2 組合矛盾時回傳 UNKNOWN。UNKNOWN 不是可用寫入 profile；opt-in binding 與 verifier 已接入此判斷，legacy caller 及 runtime 維持既有行為。不得試寫探測；054/999 按 raw 3 規則得到 V2 不代表硬體接受。

| 命令 | apiVer | operatorId | 其他欄位 |
| --- | --- | --- | --- |
| getDeviceInfo、getAirconStat | `"1.0"` | 客戶端 | deviceId 保持不變 |
| setAirconStat | `"2.0"` | 模組 MAC | 本機操作在頂層加整數 `opemode=0` |
| updateAccountInfo、deleteAccountInfo | `"2.0"` | 模組 MAC | contents.accountId 同為模組 MAC，見[共用帳戶](identity-registration.md) |

Domoticz 修正以寫入 result 0 判定接受。格式拒絕例為 20、2、10，忙碌或拒絕例為 1、11、12。2 的意義仍須依命令與版本確認。該來源另報 getAirconStat 回傳 1，與下文 **CONFIRMED_LOCAL** 010/131 的 0 不同。現有 control_verification.cpp 對寫入和讀回均要求 0。讀取相容性 **UNKNOWN**，保留現行判定、CRC 與讀回要求，不做跨版本重送。

既有 ApiClientContext 與 builder 維持 legacy 行為。新的 ProfiledApiContext 接受 caller 提供的 typed profile，讀取使用 V1 封裝，V2 寫入使用模組 MAC，僅 set 的頂層加入整數 opemode 0。UNKNOWN 寫入在取樣時間前拒絕。這是 PROJECT_POLICY / INFERRED，不代表硬體接受。獨立 opt-in parser 提供韌體 metadata，portable build-only binding 保守要求同 endpoint 的 HTTP 200／result 0 與 status identity 精確一致。獨立 opt-in verifier 已支援 caller 排程的寫入與讀回，R4-C 將上述 seam 接入 caller 驅動的 profiled runtime，legacy caller 維持既有行為。正式產品接線、註冊及硬體驗證仍待後續整合。caller 關聯不代表 authentication、freshness 或實體致動，不由 airconId 推論 MAC。legacy parser 不變，machine-readable 原有帳戶與封裝規則限 legacy/V1。

## Scope

WF-RAC local API boundary、handlers、discovery、request serialization 與 command-specific result parsing。

## Authoritative project conclusions

- `POST /beaver/command/<command>`，observed port `51443`。
- Required envelope fields：`apiVer`、`command`、`deviceId`、`operatorId`、non-zero Unix `timestamp`；`contents` handler-specific。Observed `apiVer` `1.0` 不是 universal firmware constant。
- Local command inventory：`getDeviceInfo`、`getAirconStat`、`setAirconStat`、`updateAccountInfo`、`deleteAccountInfo`；cloud/module handlers 不視為 local HTTP handlers。
- `getDeviceInfo` 是 bootstrap；response body 即使 Content-Type 不理想仍可能包含 useful JSON。Transport status 與 protocol body 必須分開解析。
- mDNS service 為 `_beaver._tcp`；advertised port 只作提示，expected API port 仍是 `51443`。
- Request 必須 serialized、one-at-a-time，約 1 秒 pacing；timeout/retry 是 upstream behavior，不是 universal constants。Result semantics 必須 command-specific。
- Reviewed 五個 local commands 都已有 portable request builder：`getDeviceInfo`、`getAirconStat`、`setAirconStat`、`updateAccountInfo` 與 `deleteAccountInfo`。builders 使用 caller-owned buffer、JSON escaping、64-bit Unix timestamp，並在 AirconStat wrapping 前驗證 CRC；project ESP-IDF runtime execution仍 pending。
- `getAirconStat` response parser 已將 contents 的 `airconStat` JSON string 經 Base64 decode、AirconStat structural parse 與 COMMAND／RECEIVE 雙 CRC gate 轉成 portable `AirconFrameView`；response `airconId` 目前 optional，其他 contents fields bounded-skip。這是 software validation；它本身不代表 portable implementation已在 ESP-IDF target上解析實機 response。
- Portable post-write verifier 只將 `setAirconStat` 的 `result: 0` 視為此 project command path 的 accepted response，接著由 caller-scheduled、bounded `getAirconStat` readback 交給既有 parser／Device Model reconciliation。accepted 不等於 physical actuation confirmed；readback count 是 caller policy，沒有硬編碼 settle delay、polling interval 或 universal retry constant。
- `CONFIRMED_LOCAL`：在兩台 `WF-RAC / wireless 010 / MCU 131` profile module，Windows PC 已收到 `getDeviceInfo`／`getAirconStat` 的 HTTP `200`、`result: 0` response；`getAirconStat` 的 Base64 payload可依既有 parser contract解讀。PC `setAirconStat` 亦獲 module 接受，並由後續 module-observed state 回報 `24.0°C → 26.0°C`。這是 command acceptance／module readback evidence，不單獨證明 physical HVAC actuation；也不驗證 ESP-IDF runtime、discovery、firmware-wide handlers、polling 或 retry tuning。見 [2026-09-02 PC local evidence](../sources/local-wfrac-pc-validation-2026-09-02.md)。

## High-risk invariants

不可把 synchronous HTTP 放進 Matter callback；不得把 cloud/MQTT handlers 當 local API；不得以 global `result = 2` 解讀所有 commands。

## Known unknowns / pending validation

ESP-IDF local transport、discovery、physical settle timing、exact polling／retry tuning 與 firmware-specific handlers：`HARDWARE_TEST_PENDING`。先前 PowerShell/native-`curl.exe` body corruption 造成的 HTTP `501` command-incompatibility interpretation已為 `SUPERSEDED`；它不是目前 firmware limitation。見 [2026-09-02 PC local evidence](../sources/local-wfrac-pc-validation-2026-09-02.md)。

## Related machine-readable contract

`api_envelope`、`result_and_error_taxonomy`。

## Provenance pointers

見 [homebridge-mhi-wfrac.md](../sources/homebridge-mhi-wfrac.md)、[homey-wfrac.md](../sources/homey-wfrac.md)、[mitsubishi-wf-rac-integration.md](../sources/mitsubishi-wf-rac-integration.md)。
