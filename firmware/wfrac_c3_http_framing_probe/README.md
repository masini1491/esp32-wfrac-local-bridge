# C3 HTTP framing diagnostic (build only)

ESP32-C3 Super Mini synthetic diagnostic, independent from W01/W05.
No board, firmware execution, Wi-Fi, sockets, DNS, TLS or WF-RAC credentials
are admitted. The fixture uses the actual ESP-IDF v6.0.2 HTTP client, parser,
event loop and an in-memory custom transport. One bounded attempt per case.

| Case | Synthetic framing | Expected observation |
| --- | --- | --- |
| F01 | Content-Length 7 | Exact JSON body and one publication |
| F02 | Chunked with zero chunk | Exact JSON body and one publication |
| F03 | No length; orderly FIN | Complete fixture body; SDK rejection is COMPATIBILITY_GAP |
| F04 | Short Content-Length | No publication; sentinel intact |
| F05 | Missing zero chunk | No publication even if JSON bytes match |
| F06 | Timeout with partial body | No publication; deadline exhausted |

Receipts preserve actual SDK return, signed length, chunk and completion
classification, body hex, event evidence, FIN/timeout, first close, cleanup,
transport destruction, deadline and caller sentinel. The synthetic tick budget
and monotonic elapsed measurement are separate. No universal hard return
bound or physical socket quiescence is claimed. A cleanup evidence gap stops
further attempts. Only six distinct complete case records and a final marker
permit review. COMPATIBILITY_GAP is not transport PASS.

Source provenance: independently authored fixtures based on [RFC 9112 sections
6.3 and 8](https://www.rfc-editor.org/rfc/rfc9112.html) (IETF Trust copyright;
no extracted code) and ESP-IDF Apache-2.0 revision
7101770dc6db2667b3c477cc31365dd1acd6db4e. See
[transport return definitions](https://github.com/espressif/esp-idf/blob/7101770dc6db2667b3c477cc31365dd1acd6db4e/components/tcp_transport/include/esp_transport.h#L43-L51)
and [HTTP completion](https://github.com/espressif/esp-idf/blob/7101770dc6db2667b3c477cc31365dd1acd6db4e/components/esp_http_client/esp_http_client.c#L1552-L1606).
No third-party GPL source or fixtures. Existing repository probe is the
build and event ownership architecture reference. Project license unchanged.

The dedicated PR-only C3 workflow builds and packages generated flash images
and parameters, effective sdkconfig, version and SHA256SUMS. Compile/package
evidence requires independent review before any flash or runtime admission.
