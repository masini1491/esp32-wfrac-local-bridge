# Mitsubishi WF-RAC Integration

## Account Management V2

**CONFIRMED_UPSTREAM**：固定的 pywfrac [repository.py](https://github.com/blues-sechseck/pywfrac/blob/00670d86b1833f4b93aad0ae689b1a886c0dcd93/src/pywfrac/repository.py)、[models/status.py](https://github.com/blues-sechseck/pywfrac/blob/00670d86b1833f4b93aad0ae689b1a886c0dcd93/src/pywfrac/models/status.py) 與 [parser.py](https://github.com/blues-sechseck/pywfrac/blob/00670d86b1833f4b93aad0ae689b1a886c0dcd93/src/pywfrac/parser.py) 顯示 status contents 的 firmType、wireless.firmVer、mcu.firmVer 與 aircon raw model 路徑。模組參考 §2.5 選版段落與 §2.8／版本表在回應來源敘述上存在衝突。此實作採 status 路徑，保留 MCU 可缺失與 caller 綁定未完成的限制，並非本機硬體證據。

2026-12-14 補充研究。下列版本只用於核對協定事實，後文原有 V1 pin 與本機 010/131 證據仍保留。

- **CONFIRMED_UPSTREAM**（MIT）[模組參考 §2.5、§2.8](https://github.com/blues-sechseck/Mitsubishi-WF-RAC-Integration/blob/5db149036bda5b6be37d32a7186b460d255bed04/docs/wf-rac-module-reference.md) 彙整 App 分析、韌體研究及使用者觀察。[整合 manifest](https://github.com/blues-sechseck/Mitsubishi-WF-RAC-Integration/blob/5db149036bda5b6be37d32a7186b460d255bed04/custom_components/mitsubishi_wf_rac/manifest.json) 指定 pywfrac 0.1.21，[account.py](https://github.com/blues-sechseck/pywfrac/blob/00670d86b1833f4b93aad0ae689b1a886c0dcd93/src/pywfrac/account.py)（MIT）可核對選版邏輯。§2.5 選版段落寫 getDeviceInfo，同節操作指引卻指向 getAirconStat；§2.8 支持後者。解析前仍須核實各分支實際回應形狀。
- [2026.12](https://github.com/blues-sechseck/Mitsubishi-WF-RAC-Integration/releases/tag/2026.12) 與 [#465](https://github.com/blues-sechseck/Mitsubishi-WF-RAC-Integration/issues/465) 記錄更新後控制相容性問題及 WF-RAC 010/142、WF-RAC-HTTPS 033/222 使用者回報。參考表列 WCBN4612L 054/999；上游維護者在 [#465 的後續留言](https://github.com/blues-sechseck/Mitsubishi-WF-RAC-Integration/issues/465#issuecomment-7681715953) 請 054 或其他新韌體使用者遇到問題時另開 issue。此留言不構成 054 已驗證的證據。**UNKNOWN**：原廠變更紀錄、個別裝置版本、上游所述單向更新及設定加密的原廠確認。V2 仍為 **HARDWARE_TEST_PENDING**。
- Domoticz（GPL-3.0）[初版](https://github.com/domoticz/domoticz/commit/c60b9680a13c2ec8ff089e95659053d4300c3b5a) 佐證寫入格式，[後續修正](https://github.com/domoticz/domoticz/commit/6faec9d9bdf3d96ecf890efb0a78b86691876ed5) 推翻以回傳狀態框判定寫入成功的做法。僅引用協定觀察，未採用其重試或識別碼回退策略。詳見 [命令與結果](../topics/api-envelope-discovery.md)。

- Repository：`blues-sechseck/Mitsubishi-WF-RAC-Integration`
- Revision：`928efd8637bcb346a4945c545ab76733eae6245c`
- License：MIT
- Priority：PRIMARY / HIGH
- Authority boundary：主要 WF-RAC protocol／API／AirconStat reference；不是 local hardware evidence。
- Important files / evidence areas：`docs/wf-rac-module-reference.md`、`wfrac/rac_parser.py`、`wfrac/device.py`、`wfrac/repository.py`、`wfrac/capabilities.py`、`wfrac/utils.py`、`tests/unit/live_captures.py`、`tests/unit/test_rac_parser.py`；issue #223 is supplementary evolving hardware/calibration discussion and issue #189 supplementary real-hardware TLS compatibility evidence, neither pinned protocol authority。
- Topics：API、R1–R7、partial timestamp、temperature、operation-data、TLS。
- Known conflicts：prose mode mapping vs code；`0x7C` stale parser comment vs newer documented hardware evidence；full-state wording vs selective set-bit evidence。Official-app-derived ambient lookup tables are network-path authority；direct CNS formulas remain cross-layer only。
- Do-not-assume：upstream evidence is not `CONFIRMED_LOCAL`；direct capability、app flags、hardware path 不自動等於 WF-RAC universal truth。
- Request-composition evidence adopted：`docs/wf-rac-module-reference.md` §3／§4.3 與 `wfrac/rac_parser.py` 的 `to_base64()`、`receive_to_bytes()`、`status_request_to_byte()`；採用 COMMAND + RECEIVE、independent CRC、official no-request sentinel、request RECEIVE ignored as control、receive-format projection 與 byte8 carry behavior。未 copy upstream implementation；JobDoesburg/homebridge-mhi-wfrac (`3d649dd6c6adbf50d405bb60961ffe820eb6241b`) 與 edwinvdpol/homey-wfrac (`bddacfff797cd82a5cbffbd10c319ca22bb5daae`) 為 command block + receive-format block corroboration。
- Supplemental `0x13` idle-context provenance（不取代 primary pin）：`blues-sechseck/Mitsubishi-WF-RAC-Integration@966cedaa731b4d28b648f6ab58a1b0a16714c3e3`（merged PR #399），`docs/wf-rac-module-reference.md` §5.4，引用 discussion #328；該新增四室內機 idle-context觀察標為 `[UR]`（user-reported），不是本地測量或 universal firmware rule。僅用於記錄 system-direction-dependent idle raw observation與其 negative semantic guards。
