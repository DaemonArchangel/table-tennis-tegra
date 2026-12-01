# Test 005A — Xenos PM4 packet decoding

Purpose: first actual guest GPU command-processing logic test, synchronous on the CPU. Existing SDK CommandProcessor protected decoder is exercised through a test subclass; GPU backend-only calls abort, never claim success. GraphicsSystem test subclass provides the real RegisterFile and Memory; no kernel state needed for these packet types. Never initialize or shut down the worker via its normal APIs, which require KernelState. Destruction occurs before guest memory release. No changes to pinned SDK or game.

Checks: big-endian raw ring words, wraparound, Type0 consecutive/repeated register writes, Type1, Type2, scratch mask writeback, Type3 MEM_WRITE and REG_TO_MEM with Endian::k8in32, mirrored physical bytes and adjacent canaries. Ring capacity 128 with spare dword, valid bounded packets only. Known upstream MakePacketType0 ignores one_reg; encode repeat bit explicitly. No MMIO, worker dispatch, interrupts, Vulkan draws or guest shaders validated here. Next 005B: real kernel-backed worker, MMIO, read pointer writeback and GPU backend initialization; inspect Runtime setup and kernel ownership before attempting.

CI: ordinary Horizon NVK and smoke NRO workflow. Watch for cross-compile of pm4.cpp, link tt-tegra-pm4, _start zero validation and Upload Test 005A PM4 decoder probe. Generated PPC workflow may run regression as well; its success not required for separate PM4 artifact if ordinary smoke succeeds. Download tt-tegra-pm4 only from green run. Place sdmc:/switch/tt-tegra-pm4/tt-tegra-pm4.nro, launch full title override at stock clocks. Expect brief blank screen then automatic exit. Send tt-pm4.log, rex_stderr.log if nonempty, crash report if applicable, note exit/freeze. Expected PASS type0-sequential-wrap, type0-repeat-register, type1-and-type2, scratch-writeback, type3-mem-write-and-reg-to-mem, physical-endianness-and-canaries, decoder-destroyed, memory-shutdown, pm4-probe-complete. All markers required. No visual pattern expected.

Status: implementation committed, CI and hardware pending.


## 2026-12-01 — Test 005A physical hardware PASS

User tt-pm4.log v0.5.0: all 11 PASS markers, no failure, final pm4-probe-complete. Memory init/physical alias, Type0 sequential ring wrap/repeated register, Type1/2, scratch masked writeback, Type3 MEM_WRITE/REG_TO_MEM, endianness/canaries, decoder destruction and memory shutdown. No real Vulkan worker, MMIO, draw or shader translation validated by this probe. No additional stderr or clock/firmware data supplied.
