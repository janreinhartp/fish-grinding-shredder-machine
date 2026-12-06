# Changelog

| Date | Change |
|---|---|
| 2026-12-06 | Scale decode follows the QLST manual: low word in register 0 (`SCALE_DECODE_S32_LE_GRAMS`). The manual reply `{0x04D2, 0x0000}` decodes as 1234 g. Word order stays unverified until a known-weight bench check. |
| 2026-12-06 | Maximum discharge time. If the bin is not empty before the latched `discharge_ms` (default 10 s), the machine faults with `FAULT_DISCHARGE_TIMEOUT` and all outputs off. Process fault only: the hardwired emergency stop and motor overloads are unchanged. The panel shows the field as Max discharge and names the cause Discharge timeout or I/O link. |
| 2026-12-06 | Max discharge minimum is 1000 ms. A stored record below that fails validation and the defaults load. While faulted with a healthy link, the instruction band says Open the menu to clear again. The state line still names the cause. |
| 2026-12-06 | I/O relationship guard. The firmware reads N4D8B08 register `0x00FD` at boot and when the I/O link returns, and never writes `0x00FD` or `0x00FE`. A value other than `0x0000` faults with `FAULT_IO_RELATIONSHIP` (panel: I/O relay mode) and turns the outputs off. Unknown blocks green, red, and Start without that fault. Clear needs a healthy link and a later read of `0x0000`: correct the module by hand, then power-cycle or reconnect. This is a process guard. The hardwired emergency stop and motor overloads are unchanged. |
