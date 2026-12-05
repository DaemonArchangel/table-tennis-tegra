# Table Tennis Tegra — maintainer and agent handoff

**Start here.** This document is the durable entry point for a new maintainer, contributor, AI-assisted development session, or downstream fork. Chat history is not required. Last substantive update: 2026-12-02 (007B reached intro logos; 007C diagnostic build pending; engineering charter adopted). This is a development project, not a playable Switch release.

## 1. Read this before changing anything

**Maintainer mandate (2026-12-02): read [ENGINEERING_CHARTER.md](ENGINEERING_CHARTER.md) first.** Static recompilation is the reference, not the final architecture. Pursue measured, incremental native function/subsystem/renderer replacements, original Xbox 360 experience at stock clocks, and validated reusable game-independent engineering across Blam-NX, PerfectDarkZero-NX and future titles. The charter governs all optimization work; it does not waive current boot/correctness gates.

1. Inspect the current branch, commit, uncommitted changes and recent history. Do not assume this snapshot is still current.
2. Read [DEVNOTES.md](../DEVNOTES.md), the chronological Tegra work log, then [the inherited Linux devlog](../docs/DEVLOG.md) and [archived upstream README](UPSTREAM_README.md). The latter is a verbatim archive of the old root README; its relative paths were written for the repository root, and its release links refer to upstream Linux releases, not Tegra releases.
3. Read [LICENSE](../LICENSE) and the upstream notices before copying or distributing any code.
4. Reconcile current code with the status and gates below. Continue the earliest unvalidated gate unless the maintainer explicitly changes the order.
5. After meaningful work, update DEVNOTES.md and this handoff's current-status section. Record exact commit hashes, commands, tool versions, errors, experiments, test results and outstanding issues. Separate measured facts from predictions. Do not invent successful builds or hardware results.
6. Preserve the root README as an empty file for now, per the maintainer's explicit request. This folder is developer-facing, not marketing or installation documentation.

## 2. Identity, objective and provenance

Repository: https://github.com/DaemonArchangel/table-tennis-tegra (main).
Goal: native Horizon OS homebrew port of Rockstar Games Presents Table Tennis (Xbox 360) on original Nintendo Switch Erista and Mariko hardware. Use static PowerPC-to-C++ recompilation, native AArch64 code and a Horizon-compatible ReXGlue runtime. No full Xbox 360 CPU emulator, x86 translation layer, Switchroot or proprietary Switch SDK is intended. Aim for correct offline gameplay with 60 Hz simulation; stock-clock 720p60 is aspirational and unverified.

| Reference | Exact baseline / status |
|---|---|
| Fork baseline | [4a66af971728044fb41075b796c67fa01f134ddc](https://github.com/DaemonArchangel/table-tennis-tegra/commit/4a66af971728044fb41075b796c67fa01f134ddc) |
| Original Windows recompilation | [davidptrssvea/Table-Tennis-Rockstar-PC](https://github.com/davidptrssvea/Table-Tennis-Rockstar-PC), MIT integration |
| Immediate game foundation | [ThisIsAkill/Table-Tennis-Linux](https://github.com/ThisIsAkill/Table-Tennis-Linux), MIT integration, Vulkan; Linux/Steam Deck and experimental Apple Silicon |
| Existing host SDK | [ReXGlue v0.10.0](https://github.com/rexglue/rexglue-sdk/tree/f5337cdc947ff6d4c4196737e2c807a48f2a1fc2) (f5337cdc947ff6d4c4196737e2c807a48f2a1fc2), pinned by build.sh |
| Candidate Horizon runtime | [nebadasSwifty/masseffect-nx](https://github.com/nebadasSwifty/masseffect-nx/tree/650e14ef109fb0d39bd68ba8d7af61fe459265b8), inspected at 650e14ef109fb0d39bd68ba8d7af61fe459265b8; not yet imported or validated |
| Phase 1 audit | [13e22ffc300cd38234771812b341b3662a8b592d](https://github.com/DaemonArchangel/table-tennis-tegra/commit/13e22ffc300cd38234771812b341b3662a8b592d) |
| Archived upstream README | [727e68daa76b4c8166866dfe9e74d7975a479155](https://github.com/DaemonArchangel/table-tennis-tegra/commit/727e68daa76b4c8166866dfe9e74d7975a479155), original blob 4089ef9850fab1ba75a2332070cc7985769702b1 |

Game edition: unmodified USA/Europe Xbox 360 retail disc; Title ID 545407DF. Local preparation must validate the edition using the existing tools. Keep retail material and generated game code private. No game assets, XEX, ISO, extracted RPFs, generated C++, compiled game NRO, private symbols/logs containing game material or credentials should be committed or publicly distributed. Preserve game-free release policy. A local user-generated NRO is the goal, not a precompiled public game download.

## 3. Historical baseline (see chronological updates at end for current status)

**Current gate: G3 / 006A.** All eleven G2 synthetic hardware probes have passed. Guest PPC, Vulkan worker, Xenos shader translation, PM4 draw, EDRAM resolve and presentation passed their bounded fixtures. Real game codegen and private ARM64 link remain unvalidated. See [G3_PRIVATE_CODEGEN.md](G3_PRIVATE_CODEGEN.md) for the current Windows-first instructions.

**Source-only preliminary research.** The fork contains the Linux port and Tegra documentation. No Horizon SDK code is vendored or patched; a separate game-free Horizon smoke target and build wrappers now exist, but the target is uncompiled. No retail code has been generated, no real NRO exists, no Switch run or measured Table Tennis CPU/GPU performance exists. The user has expressed interest in discussing additional CPU optimizations later; no specific new technique has yet been supplied.

Completed: fork acquisition, inspection of key source and build files, initial dependency/optimization research, Phase 1 notes, upstream attribution, archival README.
In progress: SDK compatibility. All 30 SDK patches enumerated and classified in [SDK_COMPATIBILITY.md](SDK_COMPATIBILITY.md); priority 0005, 0006, 0028 have exact candidate source hunk matches. Candidate already contains 0001 and a replacement for 0021. Next run the [read-only audit helper](../scripts/switch/check_sdk_patches.py) on a clean pinned full checkout, validate the offline host API and generated-code ABI, then build a minimal runtime smoke test.
G2 source drafted in scripts/switch/smoke/ and build_smoke.py/build_smoke_docker.sh; see [G2_SMOKE_TEST.md](G2_SMOKE_TEST.md). Wrapper syntax and mocked orchestration checks passed; no C++ compile or real NRO. Not started: game-specific NX compile/link, first boot, rendering, offline match, optimization experiments, game packaging.
Current blockers: no local retail XEX/generated source or tested devkitA64/Mesa environment was available; direct Git clone is blocked by DNS in this session; GitHub directory API enumeration succeeded and all 30 patches were reviewed at source level. Full checkout and real Git application checks remain necessary. No exact compiler, Mesa build or hardware firmware version has been selected or measured.

## 4. Repository navigation

| Path | Role |
|---|---|
| build.sh | Existing Linux x86-64 / Apple Silicon host build. Do not break it. |
| project/CMakeLists.txt | C++23 game host, generated code target, static libchdr, desktop plugin staging; TT_GENERATED_OPT controls generated-code optimization independently. |
| project/cmake/rexglue.cmake | SDK integration; finds SDK package or source, generated default sources and recompilation PCH. |
| project/tabletennis_manifest.toml | v0.10.0 local codegen entrypoint ../private_work/default.xex; output generated/default; overrides.toml. |
| project/overrides.toml | Game-specific function boundaries, branch thunks, registration. Retain and validate. |
| project/tools/patch_native.py, native_edits.json | 27 hash-checked patch rules: 26 functions and one PCH. Exact input/output hashes and offsets; fails closed on changed generator output. |
| project/tools/patch_menu.py | Local Flash/RPF menu patches, language changes. Never distribute modified retail archives. |
| project/src/main.cpp, tabletennis_app.h | Application entry and game hooks; architecture-dependent intrinsics, desktop integration. |
| project/src/frame_pacer.cpp, time_now.h | Monotonic frame timing; pre-swap pacing; GPU wait pause defaults to 100 microseconds. |
| project/src/native_res.cpp | Native size hooks, 640x360 minimum, EDRAM and pixel-count checks. |
| project/sdk-overrides/rex_app.cpp | Desktop ISO/CHD adapter, SDL input/audio and startup. Horizon needs a different host path. |
| project/sdk-patches/ | Local patched SDK engine changes; inventory before any merge. |
| docs/DEVLOG.md | Inherited upstream engineering history. Preserve. |
| server/, scripts/install/, scripts/release/, tools/installer/ | Desktop networking, packaging and installer; defer from core NX milestone. |
| DEVNOTES.md | Chronological Tegra research and implementation log. |

## 5. Architecture and build contract

Preferred initial design (provisional):
- Host: Linux x86-64 or a suitable macOS host for preparation; pin the existing generator and patches. Use host Python/CMake/Ninja/Clang, not Switch executables, for extraction and generation.
- Target: devkitA64/GCC, C++23, libnx, ARMv8-A Cortex-A57, statically linked ReXGlue runtime and Mesa Horizon NVK/Vulkan. Retain symbol-bearing ELF privately and package NRO locally.
- Use extracted game_root for first boot, not direct ISO or CHD. Mass Effect NX documents absence of file mmap and dlopen on Horizon; its runtime can read mapped files into RAM, making a full-disc image unsuitable without a different streaming adapter. FAT32 also constrains individual file sizes.
- Use full application-memory launch mode; not applet mode. Validate SD paths, logs, guest saves, HID, audio and suspend/resume on hardware.
- Keep a platform-specific target and scripts separate from desktop code. Names such as build_switch.sh and project/platform/horizon are proposals, not existing paths.
- Use the stock Xenos GPU translation first for correctness; if it is too expensive, profile and specialize for RAGE command streams. Do not import Mass Effect's Unreal-specific hooks or assume render performance transfers.

### Candidate runtime build evidence

At the pinned Mass Effect revision:
- sdk/cmake/rexglue_switch.cmake requires REXGLUE_SWITCH_NVK_SDK pointing to the portlibs/switch directory containing lib/libvulkan.a. It configures static NVK, libnx startup, diagnostics and NRO packaging via rexglue_switch_configure_target and rexglue_switch_add_nro.
- tools/switch/cmake/switch-devkitA64.cmake uses CMAKE_SYSTEM_NAME=Generic, REXGLUE_PLATFORM_SWITCH=ON, Vulkan ON/D3D12 OFF, aarch64-none-elf GCC, Cortex-A57 tuning, libnx specs, TLS/PIE flags. Its GPL provenance must be respected; write our own configuration or comply with applicable terms.
- tools/build_host.sh builds the host generator separately; tools/build_nro.sh builds with devkitA64 and separately prepared NVK SDK. It checks for a patched NVK symbol, demonstrating that an arbitrary Vulkan library is not automatically compatible.
- The SDK candidate is a reference, not a drop-in guarantee. Compare generated header macros, PPCContext layout, guest function registration/dispatch, weak hooks, kernel interfaces, static GPU registration, app startup, texture callbacks, exception ABI, floating-point state and compiler behavior before linking.

### Next concrete implementation gate

From a clean clone, create an isolated work branch (do not rewrite main):
```sh
git clone https://github.com/DaemonArchangel/table-tennis-tegra.git
cd table-tennis-tegra
git switch -c horizon-bringup
git rev-parse HEAD
git ls-files project/sdk-patches
git ls-files project/sdk-overrides
```
Use [SDK_COMPATIBILITY.md](SDK_COMPATIBILITY.md) as the existing patch inventory; validate it against your full checkout and run the helper described there. For each patch update files, intent, upstream status, license, conflicts with candidate NX SDK, disposition (retain/reimplement/defer/obsolete), and test. Inspect patches rather than blindly applying them. Pin candidate sources independently, including driver, toolchain versions and dependency checksums. Use the existing desktop build as a local reference:
```sh
./build.sh --iso /path/to/your/verified/TableTennis.iso
```
This is the inherited documented command, not a command executed in the audit. Do not run a target build before generated code and the target SDK contract are understood. Build a minimal no-game NRO smoke test first to isolate libnx, NVK, memory, threads and logging. Then compile/link original generated game code and validate the full hash manifest before making generator changes.

### Patch migration priorities
Preserve Vulkan texture exponent/lighting fixes, ARM floating-point exception handling, audio wait behavior, removal of per-register debug lookup, frame timing and guest function registration. Replace Linux PROCMAP_QUERY/file mmap/dynamic plugin assumptions with Horizon implementations. Review texture load callbacks and native-res hooks; keep 10 MiB original EDRAM semantics initially, defer 20 MiB extension and fidelity effects. Defer desktop updater, network play, photo mode, HD textures and unnecessary desktop UI. Bring back audio, controller and saves for the first playable milestone.

## 6. CPU optimization research and gates

Mass Effect NX contributors measured useful reductions from direct calls, register localization, nonvolatile guest access and instruction lowering; reported main-thread time about 32.4 to 29 ms in their game. These figures are not predictions for Table Tennis. Their profile notes roughly 13% fewer instructions and 3% main-thread time from local-register/codegen changes. Read their pinned sources:
- [Porting guide](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/docs/porting-another-game.md)
- [Platform notes](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/docs/platform-notes.md)
- [Toolchain](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/docs/toolchain.md)
- [Optimization paths](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/docs/optimization-paths.md)
- [Performance history](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/docs/performance-history.md)
- [Actual generator options](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/app/perf_overrides.toml)

A: correctness baseline with the original generator and verified patch hashes. Proposed compiler flags include -O3, -march=armv8-a+crc+crypto, -mtune=cortex-a57, -ffp-contract=off, -fno-strict-aliasing. Audit actual toolchain ABI flags; no indiscriminate fast-math, no ARMv8.1 LSE assumption.
B: incrementally test cr_as_local, xer_as_local, ctr_as_local, non_volatile_as_local, non_argument_as_local. Analyze register read-before-write with control flow; keep split-function and special-callee semantics, hook boundary synchronization.
C: direct unhooked calls, link-register store reduction, D-form address calculation (must preserve 32-bit wrapping), fctiwz_inline (NaN/overflow semantics), dcbt_prefetch. Do not reuse Mass Effect-specific guest addresses or LR exclusions.
D: experimental skip_msr, reserved_as_local, args_in_registers and nonvolatile guest memory. Prove ordering, atomics/reservation correctness, polling and hook compatibility. No blanket removal of volatile or locks. Native NEON/endian improvements and differential-tested hot function replacements are candidates.

Never disable patch hash verification to accommodate new output. Use separately validated profile-specific rules or tested semantic transforms. Retain original fallback. Mass Effect NX found arguments-in-registers reduced instructions without measurable incremental speed and LTO/PGO/function ordering had no measurable gain in its tests; do not prioritize blindly.

Horizon constraints from upstream hardware measurements: three application CPU cores, approximately 3189 MB full-app limit in that setup, mapping count limits and 2 MiB granules, no arbitrary file mmap, per-thread exception stacks, vector-state exception risks, guest scheduling priority 0x3B and restricted cntvct_el0 access. Treat these as upstream observations to verify, not assumptions about every firmware configuration.

## 7. Acceptance gates and measurement

| Gate | Required evidence | Status |
|---|---|---|
| G0 baseline | Exact commits, source inventory, desktop reproducibility | Partial |
| G1 SDK compatibility | Full patch table, API/ABI comparison, license review, pinned dependencies | Source matrix complete; real patch checks and ABI pending |
| G2 runtime smoke | No-game NRO + ELF, SD logging, alloc/mapping/thread/timer/input/audio/Vulkan probes | Preliminary source and build wrappers drafted; real build/hardware and extended probes pending |
| G3 game compile | Verified XEX generation and all 27 patches; successful cross link | Not started |
| G4 boot | Real hardware first entry, first rendered frame, crash logs | Not started |
| G5 gameplay | Main menu, exhibition match, ball physics, controls, audio, saves | Not started |
| G6 optimize | Fixed fixture, same clocks/resolution/cache, repeat A/B, correctness and performance data | Not started |
| G7 release | Local build documentation, game-free packaging, license notices, both hardware revisions tested | Not started |

60 FPS requires 16.667 ms frame cadence. The game advances simulation per frame; a 30 FPS cap is not a safe substitute for 60 Hz simulation without verifying timing behavior. Record guest frames, GPU completion, main/render/audio core-ms, p50/p95/p99 frame times, allocation peaks, temperature/clocks, test sequence and correctness. Measure stock clocks first. Lower render size may not help CPU-bound scenes. Test cold and warm shader caches; keep symbol-bearing ELF and crash logs locally. Compare deterministic fixtures and score/physics/save outcomes. Record failures and no-gain experiments too.

Mass Effect's porting guide explicitly calls that port unfinished (~25 FPS vs 30 target at its documented snapshot). It reported very slow initial GPU emulation, necessitating a more specialized renderer. This is a warning about renderer and memory-watching costs, not a speed forecast for our game.

## 8. Attribution, rights, and downstream forks

Preserve the original MIT notices for davidptrssvea and Akhil Moola (ThisIsAkill), BSD-3-Clause notices for ReXGlue (Tom Clay) and Xenia (Ben Vanik and contributors), and relevant third-party notices. Credit NebadasSwifty and upstream StevensND/NFSMW-NX for the Horizon runtime and optimization work. Credit Mesa, XenosRecomp, libnx, SIMDe and other authors as applicable. Mass Effect NX's app/tools/docs are GPL-3.0; its SDK uses BSD-3-Clause, and other components have distinct licenses. Verify per-file provenance and redistribution duties before import. Credit alone is insufficient. No Mass Effect code has been copied during this audit; this is original handoff documentation summarizing findings. No project license grants rights to Rockstar/Take-Two game data. See existing licenses/ and upstream license files. If distributing separately licensed tooling or binaries, review applicable source/notice obligations, including any LGPL components.

## 9. Session restart prompt (copyable)

```text
We are continuing https://github.com/DaemonArchangel/table-tennis-tegra.
Read handoff/HANDOFF.md, DEVNOTES.md and relevant code at current HEAD.
Verify the branch, commit, actual changes and dependencies; do not assume prior
chat access or that planned work succeeded. Continue the first unvalidated
acceptance gate. Preserve game-free distribution, licenses, credits, hash
validation and existing desktop behavior. Keep the root README empty until
the maintainer asks otherwise. Record exact changes, tests, failures and next
steps in the repo, and distinguish source inspection from real builds and
Switch measurements. Ask only for truly missing inputs; never request or
publish proprietary game files.
```

For an independent downstream fork, substitute the fork's URL, preserve upstream links and credit, document any deviations and verify the same gates.

## 10. Maintenance convention

After each milestone update the status, latest verified commits, dependency pins, outstanding blockers and next action here; append detailed observations to DEVNOTES.md. Keep historical source files and original notices. Mark untested choices explicitly. Do not replace old observations with unsupported claims. If work moves to another branch, record that branch and exact commit and link it from the handoff on main when appropriate.

### Current continuation pointer

[G2_SMOKE_TEST.md](G2_SMOKE_TEST.md) documents the game-free probe, candidate/Mesa dependency pins, locally verified wrapper tests, build commands and hardware log criteria. Run the G1 real patch audit on a clean external checkout before populating third-party dependencies. The G2 probe uses the unmodified candidate independently; no optional clock profiles or generator optimizations are requested. The immediate blocker is an available Docker/devkitPro/NVK build environment, followed by a real console test. Do not describe the source as a functioning NRO until compilation and device evidence exists.

### 2026-11-29 — real CI verification / workstation ready

[Run 46315534245](https://github.com/DaemonArchangel/table-tennis-tegra/actions/runs/46315534245) passed all G1 Git checks and sequential application of 0005/0006/0028 (2 files, +22/-8). See [SDK_COMPATIBILITY.md](SDK_COMPATIBILITY.md) for the full outcome. This supersedes earlier statements that real Git patch checks were unavailable. G1 generated-code ABI/offline host API still pending. G2 probe uncompiled. User has configured a native Kubuntu workstation with development on a separate 480 GB SSD. Use GitHub Actions for routine reproducible checks; local workstation for the substantial Mesa NVK build and smoke NRO. Preserve pristine candidate checkout and normal stock clocks. First local action: verify Docker/space and build candidate driver per [G2_SMOKE_TEST.md](G2_SMOKE_TEST.md); send build diagnostics if failure.

## 2026-11-29 — CI-first G2 build

Per maintainer request, defer the workstation build and use [Horizon NVK and smoke NRO](https://github.com/DaemonArchangel/table-tennis-tegra/blob/main/.github/workflows/horizon-smoke.yml) on a GitHub-hosted Ubuntu 24.04 runner. Workflow commit 149c96a23d56eadf45ab87ec5dc4684d15209c13; first [run 46316112016](https://github.com/DaemonArchangel/table-tennis-tegra/actions/runs/46316112016) was queued at creation, no outcome verified yet. Runs on workflow-file changes on main or manual dispatch; not on every source commit. Four-hour job timeout, 4 smoke compiler jobs, Mesa optimization level 2, no guest data and no priority overlays applied. Uses pinned candidate and Mesa revisions but inherited devkitPro image tag/Rust nightly are floating; provenance recorded in logs. Deletes selected unused hosted-runner SDKs and disposable Mesa intermediates to free space; no changes to user's workstation. Logs artifact horizon-smoke-logs is intended on success/failure; tt-tegra-smoke artifact only on successful packaging and entry-point verification. Artifacts are short-lived development diagnostics, not a public release. Reuse the local procedure if hosted runner resources or upstream dependencies fail. Before any release review dependency license obligations. Physical OLED test still mandatory; no claim that a NRO has been compiled or executed yet. Root README unchanged.

## 2026-11-29/30 — confirmed mixed-architecture NVK and host Rust isolation

Run 46331154358 (job 141561033675) restored the rejected v1 archive for diagnosis: readelf counted 657 AArch64 and 1,095 x86-64 ELF members, confirming the previous linker's rejection. Explicit aarch64-unknown-linux-gnu target was accepted, but the build then failed at task 878/1234, native paste proc-macro shared library: host cc received -mfix-cortex-a53-843419. The pinned build-switch.sh adds /usr/local/libexec (cross rustc wrapper) to PATH during cross configure and Ninja build, so unqualified native rustc also selected the ARM target. Logs artifact 15337949314. No new cache or NRO.

Fix dfc37aa: keep the cross compiler and bindgen absolute paths in switch_cross_file.txt, remove /usr/local/libexec from both cross-stage PATH assignments, supply a native Meson machine file with /root/.cargo/bin/rustc explicitly, and syntax-check the modified disposable build script. Preserve exact ARM64 target for Switch staticlibs, native x86-64 for proc macros. Cache epoch v3-split-rust, old v1 remains diagnostic only. No game/runtime code or clock changes. New run 46342559266 in progress/unverified at edit. Full driver architecture check and final linker verification still mandatory; AArch64 Linux Rust std may introduce additional Horizon ABI/dependency issues. Prior ReXGlue runtime/FFmpeg compiled through final link in run 46321939762. No manual tester action until NRO artifact verified. Local manual Mesa procedure now needs the same host/target isolation on x86-64, prefer CI. Credit inherited Mesa and Mass Effect NX implementation; only temporary build-script adjustments.


## 2026-12-01 — Test 001 physical hardware PASS

User supplied tt-smoke.log and rex_stderr.log from Switch OLED. Smoke version 0.1.0 reached `TT_SMOKE PASS smoke-complete`. All seven PASS markers: thread-clock, virtual-alloc-readback-free, physical-alias-readback-free, nvk-provider-presenter-init, graphics-shutdown, memory-shutdown, smoke-complete. stderr: SaltyNX raised process session cap 1 / 5; NVK non-conformance warning. No surface, draw, audio, HID or guest GPU test performed, explicitly stated by probe. Firmware, clock settings and launch mode not independently confirmed by logs. G2 initial runtime smoke passed; next isolate surface/swapchain and visible rendering/presentation. Retain existing integration rather than restart. Proposed Table-Tegris name not yet applied. No game execution or performance claim.


## 2026-12-01 — Test 002 implementation

See handoff/G2_PRESENT_TEST.md. Independent tt-tegra-present NRO uses the pinned SDK native window and Vulkan UI draw callback to clear RGB/GBR/BRG bands and observe completed submissions for each phase. Test 001 unchanged, both compiled by existing cached NVK workflow. Build fix d18c54d triggers on probe/script changes; run 46701076786 unverified. Earlier workflow snapshot 7aac754 may fail due to protected Window::HasSurface call removed in bdc85c7. Hardware visual confirmation still required, no shader or guest execution claims. Repository name unchanged per user.


## 2026-12-01 — Test 002 physical hardware PASS

User confirmed all three color patterns displayed and changed correctly. tt-present.log v0.2.0: provider, window, swapchain callback, all three GPU completion markers (submission 1, 246, 490), three phases complete, window/graphics shutdown and present-probe-complete PASS. 1280x720, VkFormat 37 (R8G8B8A8_UNORM), 733 recorded draw callbacks, not a measured presented frame count or benchmark. rex_stderr(1).log confirms NVK_SWITCH_DRAW available; 19.2 MHz is the reported measurement clock, not GPU operating frequency. SaltyNX InjectServ and SaltySD failed 0xF201, but sm: session succeeded; no impact observed on this test, do not diagnose exact cause or require SaltyNX solely on this evidence. NVK non-conformance warning remains. User visually confirms native WSI presentation. No guest shader translation, arbitrary shader execution, Xenos command processor, game performance, firmware/clock validation yet. Next: independent synthetic Vulkan shader pipeline with vertex/fragment shader and readback or observable output, then PPC/guest integration. Keep project name unchanged.


## 2026-12-01 — Test 003 native shader pipeline

Implemented independent tt-tegra-shader v0.3.0 (original GLSL, host glslang + spirv-val, embedded SPIR-V, vertex/fragment pipeline, interpolated RGB triangle with three fragment push-constant phases, fence tracking and clean teardown). CI packages all three probes against existing v3 cache. Test 001/002 unchanged. See handoff/G2_SHADER_TEST.md for CI and hardware acceptance procedure and limitations. No test results claimed until successful build and physical visual confirmation. No Xenos shader translation, guest code, performance or game integration yet; no project rename. SDK pipeline API/dispatch and swapchain retirement path inspected at pinned revision.


## Test 003 hardware result — PASS

User confirmed all seven visual checks on Switch OLED: black background, correct triangle, smooth interpolation, three permutations, no flicker/corruption, no excessive initial stall, automatic exit. tt-shader.log v0.3.0: vertex/fragment modules, layout and pipeline VkResult=0; pipeline_create_ms=9; 1280x720 format=37; completion indices 1,246,490; 733 recorded callbacks; clean resource shutdown and shader-probe-complete. rex_stderr(2).log: NVK_SWITCH_DRAW and NVK_SWITCH_DYN_UBO_DELTA advertised; SaltyNX 0xF201 persists, nonblocking for these probes. No performance extrapolation, no confirmed texture/readback or Xenos shader translation. Frame count is not presented FPS. User did not provide measured clock frequencies or firmware. Test 003 accepted on physical hardware.


## Test 004A — Synthetic PPC runtime ABI

Independent tt-tegra-ppc v0.4.0 uses exact pinned SDK dispatch signature and ThreadState, real guest function table and 9-argument Execute, big-endian stack byte verification, context alignment, TLS/LR/SP restoration, 64-bit result, CR/XER and floating compare including NaN, SIMDe wrapping vector add. No graphics initialization; same static link topology, unchanged pins/cache and prior probes. Hand-authored fixture only; actual codegen is 004B. See handoff/G2_PPC_ABI_TEST.md. No build or hardware result yet. No rename.


## 2026-12-01 — Test 004A physical hardware PASS

tt-ppc.log version 0.4.0 reached all 13 PASS markers, including function-table-and-lookup, context alignment (sizeof PPCContext=2688, alignof=64), dispatch of nine arguments, exact return 1122334455667788, big-endian stack argument, TLS/SP/LR restoration, carry/CR, ordered/unordered floating compares, SIMD lane add, table release and shutdown. User reports rex_stderr empty; consistent with the probe not creating a graphics provider, no diagnosis of logging system required. No measured clocks or firmware supplied. 004A is hand-authored ABI only; does not demonstrate actual generator or retail PPC instruction behavior.



## 004B — first actual code generation gate

Pinned SDK provides rexglue recompile-tests --bin-dir --asm-dir --output (sdk/src/rexglue/commands/test_recompiler.cpp). It accepts original big-endian PPC binaries at guest 0x82010000 and nm-style relative map offsets (sdk/src/system/map_parser.cpp adds base_address). The generated ppc_config.h, ppc_test_decls.h, ppc_test_functions.cpp and ppc_test_cases.cpp are not hand-edited. New independent host workflow builds pinned generator on Linux, creates a small original PPC fixture and validates actual generated function names/output. This is a separate gate before adding generated functions to an NRO; no device test yet. The existing Horizon workflows remain intact. No retail inputs, no project rename. Host build dependencies and generated template compatibility are pending CI validation.



## Test 004B host CI attempt 1 — XTEST dependency

Run 46712421980, job 142875229589, failed during native SDK CMake configuration at SDL3 cmake/macros.cmake:449: missing XTEST development package. Host installation and pinned dependency retrieval succeeded; no generator compilation or synthetic translation occurred. Failure diagnostics artifact 15525650021. Fix: add libxtst-dev to the host-only apt dependency list in horizon-codegen.yml; preserve SDL3 configuration and all target pins. No Switch source, graphics, runtime, or prior NRO changes. Retry triggered by workflow update; success pending.


## Test 004B host CI attempt 2 — x86-64 SIMD target flags

Run 46717284978, job 142892752476: XTEST now found and CMake configured successfully with Clang 19.1.1. Ninja failed at 529/779 compiling sdk/src/core/memory.cpp; six _mm_shuffle_epi8 always_inline errors because default x86-64 target lacks SSSE3. Artifact 15526141209. Pinned SDK CMakePresets.json includes -march=x86-64-v2 for desktop builds (also v3 variant), while tools/build_host.sh bypasses presets. Fix: explicitly set host-only CFLAGS/CXXFLAGS=-march=x86-64-v2, log/check runner CPU features SSSE3/SSE4.1/SSE4.2 before native generator build. Choose v2 rather than AVX2/v3 to match baseline preset. No source patch, no changes to ARM64 target flags or previous probes. Generator not yet linked, fixture not yet translated. Retry pending.


## Test 004B host generation PASS; Switch execution integration

Run 46718257394 job 142896254250 completed all stages successfully after x86-64-v2 host flag repair. Artifact 15525497320, generated ppc_test_functions.cpp SHA256 d0bf0b33b1f66dfa85dd8981cd513a851c9e4ba1805fab5d67aa951a1407eee5; log shows TT_CODEGEN PASS synthetic-generation. Host log confirms generation and structural checks, not execution; artifact bytes not directly inspected in chat. New workflow chains host-codegen -> reusable horizon-smoke with generated_ppc true; host logs generated implementation and produces SHA256 manifest, SDK pin and source commit. Same-run artifact download only, verify checksums, SDK pin and commit before compilation, no dependence on expiring previous artifacts. Ordinary horizon-smoke still builds the four original probes, reusable call adds fifth. No modifications to generated functions, no retail inputs, no rename. Codegen NRO builds generated ppc_test_functions.cpp alongside independent runtime harness codegen.cpp; existing function table and dispatch APIs register exact generated symbols, assert expected values for add64/wrap, stw/lwz truncation/zero-extension and big-endian bytes with canaries, negative addi/underflow, TLS/SP/LR/nonvolatile preservation and cleanup. Uses allocated guest address instead of fixed fixture memory address. Catch2 generated test cases are not compiled. Native compiler and target pins unchanged. New CI build and hardware test pending.


## Test 004B cross-build attempt 1 — GCC weak alias placement

Run 46719800304: host-codegen job 142901779939 succeeded; generation log shows all three original fixture implementations, add, stw/lwz, addi and BLR. Same-run artifact transfer and checksums passed. Switch job 142907286783 compiled generated ppc_test_functions.cpp at task 257/568, warning ppc_config.h:70 attributes not permitted in this position. Link at 559/568 failed with undefined tt_fixture_82010000, tt_fixture_82010008, tt_fixture_82010014. Diagnostics artifact 15528025588. Root cause confirmed by pinned SDK resources/templates/test/ppc_config_h.inja: legacy alias attributes ahead of extern C, dropped by GCC. Normal game code template resources/templates/codegen/pch_h.inja already has GCC-specific post-declarator alias syntax. Fix: local codegen_gcc_alias.h forced include solely for generated translation unit, uses existing guarded DEFINE_REX_FUNC mechanism, post-declarator alias/weak/noinline as upstream. Generated source and checksum remain intact, no SDK changes. Promote attribute warnings to errors for this TU. Add linked ELF nm audit: each public W alias and strong T __imp__ body must exist at identical address. Minimal standalone host GCC reproducer of corrected macro compiled, linked, executed and showed matching W/T address; actual devkitA64 validation pending. No changes to previous four probes. New workflow required; do not rerun failed old revision. Hardware instructions unchanged.


## 2026-12-01 — Test 004B physical hardware PASS

User supplied tt-codegen.log v0.4.1. All 13 PASS markers, all five actual/expected results exactly matched: add64 0000000100000023, add wrap 0, stw/lwz 00000000abcdef01, stored bytes abcdef01 and canaries intact, addi negative 4, underflow fffffffffffffffd. Guest function table, dispatcher restoration, release and memory shutdown passed; final generated-ppc-probe-complete. Actual automatically generated synthetic PPC code executed on Horizon ARM64. No real XEX, full ISA, guest kernel, branches beyond BLR, MMIO or performance validated. No stderr or clock/firmware data supplied. Prior four probes remain accepted.


## Test 005A — synchronous Xenos PM4 decoder

Implement independent tt-tegra-pm4 v0.5.0 against actual pinned CommandProcessor::ExecutePacket(RingBuffer*) and RegisterFile, physical guest heap alias. Subclasses provide only test wiring; unsupported backend virtual methods abort, no success stubs. Do not call Initialize/Shutdown or SetupGuestGpu: those create kernel-backed worker/vsync threads and register MMIO; separate 005B gate. Valid bounded ring streams: Type0 consecutive writes across wrap, repeated register bit 15 explicitly encoded (pinned MakePacketType0 ignores one_reg), Type1 pair and Type2 NOP, scratch mask/writeback, Type3 MEM_WRITE and REG_TO_MEM with 8-in-32 endian and canaries. No backend GPU work, no guest shader translation. Uses unchanged candidate and static Xenos linkage. Build/package in horizon-smoke workflow, previous probes unchanged. See handoff/G2_PM4_TEST.md. CI and hardware pending. No project rename.


## 2026-12-01 — Test 005A physical hardware PASS

User tt-pm4.log v0.5.0: all 11 PASS markers, no failure, final pm4-probe-complete. Memory init/physical alias, Type0 sequential ring wrap/repeated register, Type1/2, scratch masked writeback, Type3 MEM_WRITE/REG_TO_MEM, endianness/canaries, decoder destruction and memory shutdown. No real Vulkan worker, MMIO, draw or shader translation validated by this probe. No additional stderr or clock/firmware data supplied.


## Test 005B — kernel-backed Xenos/Vulkan worker

Added separate tt-tegra-guest-gpu v0.5.1. Actual rex::Runtime::Setup, KernelState, dispatcher, presentation-capable xenos/vulkan plugin (no window), real Vulkan CP and vsync threads, MMIOHandler CheckLoad/CheckStore callbacks, physical ring/read-pointer writeback. Two batches with endpoints 28 and 4 of 32 words; second Type3 header at index 31 wraps payload across index 0. Verify output bytes, scratch register and canaries after GraphicsSystem::Shutdown joins workers; Runtime::Shutdown owns final kernel/memory teardown. SDK GraphicsSystem::Shutdown idempotent (clears owned resources), intentionally called before final output inspection. No game assets, clocks or prior probe changes. Polling real guest volatile readback reflects SDK guest-memory semantics, does not prove C++ memory-model race freedom. 20-second per-batch timeout only covers readback polling, not setup, shutdown or a GPU hang. Uses direct callback dispatch not exception-driven MMIO. No guest draws, real XEX, or translated Xenos shader. Build/hardware pending. See handoff/G2_GUEST_GPU_TEST.md.


## 2026-12-01 — Test 005B physical hardware PASS

User tt-guest-gpu.log v0.5.1: runtime-status 00000000; all 10 PASS markers including physical ring and alias, MMIO lookup/read, asynchronous submissions with readback 28 then 4, graphics shutdown, output/canaries, ring release, runtime shutdown, final guest-gpu-probe-complete. rex_stderr(3).log: NVK non-conformance warning and SaltyNX 0xF201 remain nonblocking; sm: session succeeds; thread slots 11/96, sessions 1/5, transfer memory 1/32 at sample time. No clock/firmware measurement or exception-driven MMIO; no guest draws. Prior seven probe results remain accepted.


## Test 005C1 — original Xenos shader translation

Add separate tt-tegra-ucode v0.5.2: original 6-dword vertex/pixel microcode fixtures (ALLOC, EXEC_END, ALU MAX c0,c0 export position/color0). Verify SDK decode, analyze/disassemble, translate with actual Vulkan device feature profile, check SPIR-V instruction structure and entry point stage, dump binary, create real VulkanShader module, destroy owned resources before provider shutdown. No retail bytes or SDK changes. Split 005C into C1 translator/module creation and C2 real guest draw: module creation alone does not demonstrate NAK pipeline compilation, descriptors, shader execution or rasterization; fixture correctness beyond decode and translator acceptance requires later semantic tests. CI/hardware pending. See handoff/G2_UCODE_TEST.md. No rename.


## Test 005C1 CI attempt 1 — missing glslang include usage requirements

Run 46738889934, job 142970225538, step 14: SDK retrieval, NVK preparation and CMake configuration succeeded; Ninja failed at 257/575 compiling ucode.cpp. Fatal missing SPIRV/SpvBuilder.h from SDK include/rex/graphics/pipeline/shader/spirv_builder.h:18. Diagnostics artifact 15536774755. Pinned sdk/src/graphics/CMakeLists.txt links glslang::SPIRV and glslang PRIVATE to rexgpu-xenos, so normal plugin consumers do not inherit their include paths. This probe uses translator internals directly. Fix only tt-tegra-ucode: explicitly link existing pinned glslang::SPIRV and glslang targets after rexglue_configure_target; add pinned thirdparty/glslang include root and configure-time header existence check. These archives are already in the existing static link closure; no new library version or SDK source changes. No shader fixture, translated semantics, clock settings or previous probe changes. Compile/link and physical translation remain unverified; retry triggered by CMake edit. Hardware procedure unchanged.


## 2026-12-01 — Test 005C1 physical hardware PASS

tt-ucode.log v0.5.2: 13 PASS markers, no failures. Vertex disassembly ALLOC position, EXEC_END, MAX oPos,c0,c0; pixel ALLOC colors, EXEC_END, MAX oC0,c0,c0. Translation elapsed 0 ms (below millisecond resolution) and 1 ms, respectively. Vertex 6184 bytes and pixel 8976 bytes, both shader modules created and clean shutdown, ucode-probe-complete. stderr only NVK non-conformance warning, no SaltyNX warning in this run. No performance extrapolation, pipeline compilation, or shader execution proven.

User supplied actual SPIR-V dumps. Independent binary parse: SPIR-V 1.5 both, magic 07230203, generator 001a0001, ID bounds 134/268, reserved word zero, 294/453 instructions with every word count nonzero and in bounds, entry points main Vertex/Fragment, expected set 0 binding 0 shared memory and set 1 binding 0 system, 1 VS/2 PS float, 3 bool-loop and 4 fetch constants; PS color output location 0. SHA256 vertex 03365be2bf837c8c7024dd2a6b46e88979a1c7a0159969eeefdafe6e40ed75a5; pixel a60334738fe1e5f20796176c6c79bc4b1da08ed1f879c976e4cb480069753428. Full spirv-val unavailable in chat container; structural parse only, not full validator or semantic proof. No raw dumps committed. No measured clocks or firmware.


## Test 005C2a — translated shader pipeline and visible draw

Separate tt-tegra-translated-draw v0.5.3: actual on-device Xenos VS vfetch r1,r0.x,vf0 (float4 stride four dwords) then MAX oPos,r1,r1; original PS MAX oC0,c0,c0. Analyze and translate both with real device features, create VkShaderModule, actual graphics pipeline and submit native triangle draw to previously verified presenter render pass. Bind SDK SystemConstants and five UBO bindings plus shared-memory SSBO using immutable 4KiB host-visible coherent buffers; real vertex data, three positions, cyan pixel constant, no descriptor reuse mutation. Explicit one shared-memory binding requirement, no full 512MiB guest memory backing; only 12 words accessed. Require correct decoded vfetch and actual vertex bindings. Set index min/max and line-loop sentinel, NDC identity and all alpha pass flags, color bias 1. Surface detach retires submissions before descriptor/buffer destruction. Four-second visible hold after first completion; 20-second UI-loop timeout only, not hard watchdog. This is deliberately C2a (actual translated shader execution via native Vulkan draw), not C2b (guest PM4 draw/resolve and real CP pipeline/EDRAM state); no game data, pins/clocks/previous probes changed. Build/device pending; fixture and descriptor semantics need hardware verification. See handoff/G2_TRANSLATED_DRAW_TEST.md.


## 2026-12-01 — Test 005C2a physical hardware and visual PASS

User confirmed 7/7 visual checks: cyan triangle on black, correct shape/color, no flicker/corruption, no excessive compile stall, held ~4 seconds, automatic exit. tt-translated-draw.log v0.5.3: all 11 PASS markers, all VkResult 0, translated VS vfetch_full r1,r0.x,vf95 (SDK disassembler nomenclature; fixture decoder index 0, do not infer different register), serialize/MAX oPos,r1,r1, PS MAX oC0,c0,c0. Six buffers allocated/mapped and both descriptor sets bound, pipeline creation 45 ms, extent 1280x720 format 37, submission 1 completed, 487 recorded draw callbacks (not FPS), shutdown and translated-draw-probe-complete. rex_stderr(5).log: NVK nonconformance and existing SaltyNX 0xF201 warnings; NVK_SWITCH_DRAW and NVK_SWITCH_DYN_UBO_DELTA advertised, 19.2MHz measurement timer not GPU clock; thread slots 4/96. No game performance extrapolation. Actual shader translation and execution validated using native Vulkan draws, not PM4 draw/resolve.


## Test 005C2b — real PM4 draw and EDRAM resolve

Added independent tt-tegra-guest-draw v0.5.4. Reuse physically validated Runtime/worker/MMIO callback harness and original shader fixture from 005C2a, now load via IM_LOAD_IMMEDIATE on real primary ring. Set Xenos viewport/scissors/color target/float constants/fetch registers; actual DRAW_INDX_2 auto-index triangle; switch RB_MODECONTROL to copy, vf0 six-dword screen rectangle and copy registers, DRAW_INDX_2 rectangle triggers real IssueCopy. Two oversized triangles produce white then green 64x64, separate aligned tiled destinations, require 4096/4096 exact RGBA pixels in each and four guard bytes after joining worker. Actual SDK readback_resolve=full, async_shader_compilation=false diagnostic-only; no direct Vulkan draw, no success stubs, no proprietary data. Ring progress markers 1 shaders loaded, 2 first draw consumed, 3 first copy consumed, 4 second draw consumed, 5 second copy consumed; ring consumption alone is not GPU correctness. 60s polling timeout not a watchdog for hung shutdown. Source/fixture/register state and tiled readback assumptions pending actual CI/device verification. No guest swap/presentation, texture sampling or game boot yet; separate next gate. No changes to earlier probes/pins or stock clocks. See handoff/G2_GUEST_DRAW_TEST.md.


## 2026-12-01 — Test 005C2b physical hardware PASS

User tt-guest-draw.log v0.5.4: runtime status 0, ring 156/156 words consumed, marker 5, all 10 PASS markers, both 4096/4096 pixels exact white FFFFFFFF and green 00FF00FF, guards intact, clean shutdown. Independently read both supplied 16384-byte dumps: white 4096 identical FFFFFFFF pixels, SHA256 0fbba07a833d4dcfc7024eaf313661a0ba8f80a05c6d29b8801c612e10e60dee; green 4096 identical 00FF00FF pixels, SHA256 3d558540e8c59a9e6915aaa700c8d714c8927167920bf0bcf84c4ece2589f368. No raw dumps committed. stderr NVK warning and NVK_SWITCH_DRAW/DYN_UBO_DELTA availability only. Actual guest PM4 draw, real CP pipeline/EDRAM resolve and synchronous readback verified; uniform colors do not test tiling layout independently, channel ordering, depth, or performance. No measured clocks. No guest swap yet.


## Test 005D — guest framebuffer presentation

Added tt-tegra-guest-swap v0.5.5 based on successful 005C2b. Keep same original shader and draw/resolve state, disable CPU resolve readback, synchronous shader compilation for diagnosis only. Construct tiled RGBA8 tf0 descriptor at each resolved destination and send actual PM4_XE_SWAP with SDK signature, matching VdSwap packet sequence (not calling actual guest import). Two immutable ring segments; UI tick waits for each endpoint and progress marker then holds three seconds, submits second batch, requests actual presenter paint, detaches window before runtime shutdown. No native Vulkan draw or CPU framebuffer upload. Command consumption does not prove guest output published or physical display; human white then green confirmation required. No hard timeout for driver hang or teardown. CI/hardware pending. See handoff/G2_GUEST_SWAP_TEST.md. No previous probe changes or clock overrides.


## 2026-12-01 — Test 005D physical and visual PASS

User tt-guest-swap.log v0.5.5: runtime status 0, endpoints 133 and 186, markers 6 and 7, all 10 PASS markers, final guest-swap-probe-complete. User confirmed 6/6 visual checks, correct white then green, uniform colors, no flicker/corruption, ~3s each, automatic exit. CPU resolve readback disabled. rex_stderr(7).log: expected NVK warning, NVK_SWITCH_DRAW/DYN_UBO_DELTA advertised, SaltyNX 0xF201 nonblocking, 12/96 thread slots. Previous ordinary CI 46774345136 and compatibility 46774345201 passed; synthetic regression 46774345302 in progress when checked. G2 planned synthetic graphics acceptance complete. This proves the selected original synthetic guest draw/resolve/swap path, not every GPU feature, actual VdSwap import, game boot, audio, HID or game speed. No clock measurements. Eleven physical probes accepted.


## G3 / Test 006A — private production code generation

Added reusable CI-built x86-64 Ubuntu 24.04 host generator kit; relocates executable and SDK-local dynamic libraries, checks ldd, reruns synthetic generation in relocated kit, includes upstream notices and SHA256 manifest. No retail inputs to CI. Private prepare_game.py verifies exact known retail XEX fingerprint from disc_image.py, pinned kit and checksums, stages clean manifest/overrides and local XEX under Git-ignored build/switch-private/<run-name>, invokes genuine production codegen without force, checks expected outputs and inventories all 27 desktop native edits against exact input/output hashes without modifying them. Redacted compatibility.json only (counts, project-authored rule names, status); raw log and generated output stay local. Test audit with synthetic text in CI. No local codegen executed yet; no game NRO built; do not apply stale desktop offsets to new SDK output. Next: use report to port required offline hooks, choose conservative generated ABI and compile private Horizon host target. Desktop UI/network/features remain untouched. See handoff/G3_PRIVATE_CODEGEN.md.


## 006A — Windows-native host kit

User confirmed no WSL2 or Ubuntu. Do not require Linux/WSL or Docker Desktop for local production codegen. Add separate Windows 2022 hosted CI using x64 MSVC environment and Clang, x86-64-v2 SDK flags, Vulkan backend (matching Linux host), same pinned SDK, build rexglue.exe. Bundle executable, output-directory DLLs and notices; retest synthetic generation from relocated temp folder with restricted PATH, verify checksums using portable Python instead of sha256sum. prepare_game.py chooses native rexglue.exe on Windows and uses Git-compatible forward slash paths. Retain Linux option. CI and user PC execution not yet verified; Windows VC runtime may be needed. This only resolves local code generation, not final private devkitA64 build, which needs its own native Windows toolchain/packaging plan. No game data in public CI, no stale edits applied.


## 006A — simplify private Windows preparation

User already has an extracted disc and asked to skip manual codegen. Static recompilation still requires translation of the exact retail PPC executable; extraction alone cannot replace that step. Extend prepare_game.py to accept --game-root (directory containing default.xex), the direct kit ZIP or the GitHub outer artifact ZIP, using temporary extraction with path/duplicate checks. Existing --xex and unpacked kit modes remain supported. Preserve exact XEX fingerprint, SDK pin/checksum checks, private staging, no forced continuation, 27-rule compatibility audit and no upload. Added game-free tests for directory resolution, both ZIP forms, temporary cleanup and traversal rejection. CI baseline at 66fc090f: SDK check green, Windows host kit and synthetic regression in progress when inspected; no production codegen or game NRO yet. Final native ARM64 build remains separate. No retail inputs in CI, no clock changes. Root README unchanged. New tests/Windows kit not yet validated.


## 006A — Windows CI attempt 1: filesystem path type

Run 46777483366, job 143106676495: SDK fetch and CMake configure passed; Ninja reached task 563/774 before host_path_index.cpp:288/290 failed (std::rename expects const char*, Windows filesystem::path::c_str returns wchar_t*). Apply only the exact pinned host-path rename block in Windows host CI using std::filesystem::rename(path, path, error_code), retaining the remove/retry/error behavior. Verify clean starting revision and exact resulting file, reject all other tracked edits at packaging, include patch script in kit provenance and checksums. Linux and Switch runtime sources unchanged. This is a targeted source fix, not yet verified by Windows compilation or relocated codegen. Retry on the new revision; no user-side SDK installation required.


## 006A — CI attempt 2: move-only deque and synthetic hash fixture

Windows run 46778747871, job 143111987361: original filesystem rename fix passed compilation, now task 571/774 startup_trace.cpp failed in MSVC STL construct_at copying unique_ptr inside vector<deque<unique_ptr<FileHandle>>>. The outer vector can select copy when deque move is potentially throwing. All pool uses inspected: resize once, indexed FIFO access, iteration and clear only. Replace outer vector with deque in Windows host build; keep inner FIFO, ownership and operations unchanged. Exact patch allowlist now two pinned files; verify status with unstripped porcelain lines and check full file contents before packaging. Linux and Switch targets unaffected. Linux run 46778747909, job 143111809332: synthetic generation passed, unit test failed because its concatenated fixture omitted separator newline needed to hash the expected bodies using the unchanged desktop regex. Join fixture bodies with explicit separator and assert exact match boundaries; do not normalize hashes or change production audit. Three other tests passed. Move game-free tests to start of both CI workflows to fail fast. SDK check 46778747802 passed. New native compilation and relocation remain pending; no game data used.


## 006A — Windows ZIP test platform normalization

Windows run 46781704992, job 143121281515 failed early on unsafe archive path test. Python ZipInfo normalizes backslashes to forward slashes on Windows during construction; create malformed raw ZIP names explicitly for the regression, and validate orig_filename rather than normalized filename during extraction (also reject NUL). Retain exact fingerprint/checksum checks. No Windows native compile reached in this run; new CI required. SDK compatibility 46781705082 passed. User provided Windows setup instructions for GitHub Desktop clone and local Python/Git; no game file upload.


## 006A — Windows native compile PASS; packaging attempt 1

Run 46783451382, job 143127282107: game-free helper tests, SDK retrieval, both compatibility patches and full Windows native rexglue build succeeded (step 7); step 8 packaging failed at bundle_windows.py:45 with WinError 5 on unused sdk/thirdparty/moltenvk/MoltenVK/include/MoltenVK. License enumeration called is_file() on every path before checking the basename. Filter by license/copying/notice basename first; retain errors on actual candidate notices, keep all notices and exact patched-source validation. Add game-free regression tests with mocked inaccessible non-notice and actual copied license, plus inaccessible notice must fail. Improve relocated generator --help diagnostic with captured output and hex exit status. Linux synthetic run 46781705032 and latest SDK compatibility 46783451503 passed. Windows executable compiled but no relocated fixture or ZIP artifact yet. No retail inputs, runtime or clocks changed. User has cloned repo, installed prerequisites, and located extracted disc; no user action until validated kit available.


## 006A — Windows relocated synthetic codegen PASS; checksum validation failure

Run 46785098042, job 143132901529: helpers, SDK retrieval, native compile, license collection, relocated codegen --help and synthetic recompile-tests all passed (TT_CODEGEN PASS synthetic-generation). Packaging then failed in prepare_game.check_kit with combined invalid/duplicate path error before ZIP upload. The packager passed an unresolved temporary kit path while individual entries were resolved; Windows TEMP aliases could produce a false containment failure (exact entry was not logged, so cause not proven). Canonicalize root first, resolve packager temp root, split escape/duplicate/non-file diagnostics including offending kit entry, retain SHA256 and DLL coverage checks. Add synthetic tests for unresolved root, ZIP roundtrip, tampering, duplicate, missing and escaped entries; verify completed archive using same loader as local user before upload. Latest Linux synthetic and SDK checks both green (46785098030/46785097993). No retail inputs, runtime or clock changes. Windows generation has been demonstrated on synthetic fixtures only; archive upload and private retail generation remain pending.


## G3 / 006A — production retail codegen PASS; begin 006B

User supplied redacted compatibility.json: pinned SDK 650e14ef, supported XEX true, exit 0, no missing outputs, 16993 function definitions, 25 exact-input rules, two different (tabletennis_pch.h and sub_8235B750), no missing/duplicate rules; native_edits_applied=false, nro_built=false. Windows actual retail generation is validated. Review native_edits.json: differing function inserts desktop BeforeSwap pacing; header rule includes desktop import hooks and null-indirect fallback. Do not apply either blindly; defer all desktop native edits for an explicitly unpatched first compile/link baseline, NOT a playable offline release. Introduce separate scripts/switch/game CMake target consuming original private sources.cmake and PCH, real pinned SDK ReXApp lifecycle and Xenos backend with milestone logging, extracted game_root beside NRO and private saves/cache. Conservative -O1 for generated code, no fast-math, clock overrides or success stubs. Separate game-free host API object compile in smoke CI; never link or package that contract object as a game. Private Windows cross-build dependency kit remains unresolved; real generated compile/link and boot not attempted. Root README and existing probes unchanged. See handoff/G3_GAME_BUILD.md.


## 006B — host compile attempt 1 and native Windows cross-build preparation

Runs 46794718340 (job 143165850313) and 46794718166 (job 143174418938) built all existing synthetic probe targets; new host contract failed on rex/ui/style.h missing imgui.h. SDK runtime links imgui privately; add the same explicit target include property used by rexglue_switch_configure_target, and build host contract before the larger probe target batch. SDK compatibility 46794718092 passed. Prior Windows generator 46791503498 and synthetic regression 46791503509 green. Prior logs report GCC 15.2.0 and NVK SHA256 e71836fdcff422faaed29d437155a1332d0fa9e6517b94d04bcd9574ea787dde. Export game-free NVK from successful ordinary smoke CI with pinned source notices/patch, SHA256, compiler version and exact target archive/linker-spec checksums from same devkitPro base. Native private build_game.py accepts existing 006A run and extracted NVK artifact, validates XEX, original manifest/overrides, compatibility audit, pins, ABI dependencies, patched driver symbol, ignored output and ELF entry. Explicit --prepare-sdk fetches pinned game-free source dependencies, preserves byte-sensitive FFmpeg config and never downloads or uploads retail material. Use native devkitPro Windows distribution, CMake and Ninja; do not install devkitPro via pacman in CI per upstream guidance. Full Windows cross-compile and driver export unverified, no user-side game build yet. Existing generated files remain untouched. No runtime, clock or desktop patch changes.


## 006B — green host contract and optional private hosted build

Ordinary smoke run 46802142581 (job 143190985296) green: retail host object compiled, all probe builds passed, NVK export PASS, artifact tt-nvk-sdk ID 15566869518 (27.8 MB), GCC 15.2.0. User provided the generated ZIP directly in chat; inspected intact, 185 files / 93.7 MB uncompressed, 89 C++ units in declarative sources.cmake (all present), 16993 unique definitions, no explicit REX_UNIMPLEMENTED calls. The two mismatches remain deferred, not blindly edited. User authorized sharing with ChatGPT, not automatic transfer to a GitHub repository; no archive or derived source pushed. Chat execution environment has no devkitA64, Docker or working GitHub network access. To avoid a local compiler installation, prepare an opt-in PRIVATE hosted Actions template (not enabled in public repo), requiring user-owned private repository and explicit placement of generated.zip and trusted tt-nvk-sdk.zip. Guard private repository visibility, pin port and SDK, verify inputs and target ABI, compile with two jobs, upload only private NRO. Template and extraction helper are game-free; no actual retail build or private repository created. Private hosted build remains unverified and must be explicitly chosen by user. Keep local build option unchanged.


## G3 / 006B accepted — first private retail ARM64 NRO; G4 / 007A hardware boot pending

Private hosted build succeeded against public port revision 1af7c4c: verified generated input (16993 unique function definitions, 89 C++ units), NVK input, pinned SDK, compiler and target ABI checks, ARM64 compile/link, zero-address _start, NRO packaging and private artifact upload. Terminal marker TT_GAME PASS private-arm64-link. Compressed artifact approximately 15.2 MB. The private repository is the chosen build path; no retail source or NRO transferred to the public repository. No desktop edits applied, no claim of boot or gameplay. First boot: place tt-tegra-game.nro in sdmc:/switch/table-tennis-tegra/, copy full extracted disc contents into game_root/ (default.xex directly inside), use full-memory title override, stock clocks. Keep existing console loader settings initially; if address-space allocation fails diagnose the actual log before changing settings. Start with fresh config/cache, record first visible output, whether app exits/hangs/crashes, and TT_BOOT milestones; collect redacted logs under logs/ including rex_stderr.log and crash report if present. No raw game assets/code/logs in public CI or repo. Do not repeatedly relaunch a crashing build. Next step 007A: actual guest startup evidence, then targeted offline/runtime fixes; no speculative patch application before test.


## G4 / 007A — actual guest starts; reproducible early memory fault

Three physical Switch runs of the first retail baseline: environment, pre-setup, real NVK Tegra X1 device and 1280x720 swapchain, guest arena, read-only game_root mount (61 entries), function table, XEX loaded, runtime ready, guest thread created, RPF reads, graphics interrupt callback and initial pipeline creation all observed. First presentation skipped due to asynchronous placeholder draw; no successful game frame or playable boot confirmed. About 1.6 s after guest creation all three runs fault at identical image-relative PC 0x13f0100 / LR 0x13eff30, same instruction word 0x38604a80, guest FAR 0xcdcdce80, registers containing 0xcdcdcdcd and 0xdddddddd, identical frame chain. Poison-pattern pointer suggests object lifetime/initialization issue, not yet proven. Missing cache: warnings precede fault but pinned SDK explicitly does not register cache:; do not infer causality or hide failure. No change to runtime, caches, graphics, clocks or generated code yet. Original private artifact lacked unstripped ELF (CI retained only NRO); private workflow updated to rebuild original public source revision, compare complete NRO text (excluding header) to original private NRO and observed instruction word, resolve PC/LR/return frames using addr2line and disassemble nearby instructions, retain matching ELF and private diagnostic artifacts for future tests. If text differs, symbol mapping is provisional; no blind patches. Private workflow changes trigger builds on main; no public transfer of retail material or raw logs. Await actual diagnostic CI result before choosing targeted 007B runtime fix; no new hardware test requested for identical rebuild.


## G4 / 007B — exact symbol mapping and narrow constructor experiment

Fourth hardware launch of unchanged baseline repeated 007A fault, same relative PC/LR, fault word, guest address, and frame chain. Diagnostic CI 46813603013 passed exact original/rebuilt NRO text comparison and symbolized crash. Immediate cause: a constructor dereferences an uninitialized resource pointer before the separate binding routine runs; source inspection confirms the byte read selects a transform path. Private build commit b438c867d868665d4599dd177271c77a32137d1c adds an exact-hash-guarded experiment selecting false only for the observed 0xcdcdcdcd poison pointer, without modifying the field or valid pointer loads, plus bounded diagnostics for later actual bindings. This is not a proven final semantic repair: transforms and subsequent pointer use require hardware validation. Default private variant 007B, optional baseline retained; matching ELF and build provenance retained privately, baseline PC symbolization only for baseline. No changes to public generated material, clocks, renderer, VFS or SDK pin. Original generated ZIP unchanged. CI and hardware validation pending. Test once using new NRO, report TT_007B markers and visible output or crash; no regeneration or user toolchain changes.


## G4 / 007C — intro logos displayed, second fault and performance profiling

007B hardware: five original constructor poison-pointer guard events, no later source-bound marker observed, startup logos displayed, second guest read fault ~151.8 s after boot at guest 0x18. No menu/match confirmation. Private source inspection identifies a null backing pointer in the update routine; sibling routine already null-checks same field. Private commit feaf3a41a87ab3e91fcc22df6b5083b7c152913c adds guarded experimental early epilogue for null backing only, first 16 logs, retained 007B ELF/NRO symbol resolution with instruction check. Default 007C also enables SDK stack sampling (1ms after warmup), adds bounded cumulative guest-swap interval histogram, -g1 generated debug line tables while retaining -O1. Passive mode via empty logs/rex/passive_profile.flag; keep prior build variants. All existing per-thread CPU, GPU work counts, memory, audio, storage, clocks, libnx and fence wait diagnostics remain. No GPU hardware duration instrumentation yet; do not equate accumulated waits with GPU busy. 007B passive baseline: 14 nonstartup report blocks, slow phases 4.1–5.0 guest FPS, simpler phase 25.4/27.5 FPS. Early 1454–1476 draws/frame, late 74–90; one worker ~100% CPU, 8904–9906 emulated reads/s in light phase, 34 logged NVK native submission pressure messages, 0.60ms mean presenter overhead, usually no new pipelines during slow phases. Bootstrap 1-tick startup report invalid for rates; exclude. No confirmed gameplay FPS. Establish stock-clock matched passive vs stack-sampled baseline before optimizing. User explicitly requires comprehensive instrumentation; next add actual GPU timestamps with availability and overhead checks, per-pass timings, frame pacing, CPU hotspot symbolization, fault/IO/audio latency, reproducible A/B metrics, cold/warm cache separation and visual correctness. Avoid game-specific performance assumptions inherited from other titles. Private source and raw diagnostic logs stay private. 007C CI/hardware pending; no clocks, renderer or allocator changes.


## G4 / 007D — network service lifecycle, verified sampling and first hotspot

007C hardware logs confirm stack sampling active and swap histogram populated; 007C guard ran, then different null read 6 ms later, at ~148.5 s from environment stage. Source analysis (private ZIP): network manager's mode bit can remain set despite absent service object; init/shutdown paths and notification/update dispatch implicate service availability, not yet exact reason for failed initialization. 007D private commit 8ec81fd65e1f9320d99328b25f4ea8040db87fa6 guards only inconsistent mode+null-service state, logs socket/state/flags, and logs actual service-create result. Original early epilogue preserves stack; no fake successful service. Exact fault mapping pending retained 007C artifact verification (NRO hash + instruction word in NRO and ELF). 007C baseline: 13 normal 10s reports, 4.8–4.9 FPS slow phases, 205–207 ms swap intervals even as draw count falls from 1454–1474 to 76–91; 28.1 FPS two-draw phase, 36.11 ms, 10175 emulated reads/s. Worker near 100% one core, narrow instruction cluster dominates active samples (top instruction 38.7–47.8% across slow intervals). GPU command thread 89% sampled kernel wait early, presenter 0.60ms mean. Private 007D CI resolves worker, GPU wait, movie main thread and audio hotspots against actual retained 007C ELF/NRO, no speculative optimization yet. Need determine loop semantics and compare matched passive mode, actual GPU timestamps remain unimplemented. No menu or gameplay confirmation; stock clocks unchanged. Prior variants retained. Test 007D once when green and collect four logs. No raw logs or generated code public.


## G4 / 008A — 007D survives post-intro, first native performance experiment (2026-12-04)

007D physical report: no crash reported; engine log spans ~346.7 s, main-menu movie read and sustained subsequent rendering, no confirmed match. 33 normal profiler blocks. Stock handheld 1020/307.2/1331.2 MHz, 3 application cores. Slow intro ~206.7 ms / 4.8–4.9 FPS; movie-like phase 36.11 ms / 28.0 FPS; later rendering 754.82–887.57 ms / 1.1–1.4 FPS, 579–924 draws, 20.5–23.8 resolves (~8 screen equivalents), ~5–7 submissions/frame; 334 logged native submission-pressure warnings, actual count may be higher. 007C verified retained symbols identify sub_82359DC0 GPU-progress poll as dominant worker hotspot: 100-count stack loop with db16cyc no-op in generated code, same issue recognized by desktop pacing edit. GPU wait stack confirmed nvFenceWait through nouveau_horizon_channel_submit_locked and nvk_queue_submit; GPU command thread waiting, not CPU recording dominated. 008A private commit 48f26110967b7f0a037d0464109eb92853f7fb62 uses bounded 50 us requested native sleep in place of only artificial countdown, preserving final scratch/register/CR6 state and all completion predicates/watchdog. Same-binary reference via logs/rex/spin_reference.flag at launch; prior variants preserved. Adds interval counts/CPU wall time for native poll sleep, command replay and vkQueueSubmit, not GPU execution time. Exact 007D retained ELF mapping requested in CI. Test paired native/reference with matched profiling and clocks/cache; passive mode for acceptance. No FPS improvement claimed yet. No clock, compiler, render-quality or actual GPU synchronization change. Next: real GPU timestamp instrumentation with query availability and safe retirement, transfer/resolve pass timings, NVK pressure attribution, independent submission-batching experiment after synchronization audit. Audio sub_824631B8 and movie poll sub_8235AA78 remain candidates; avoid tuning unmeasured functions. Record visual/audio correctness and actual match baseline before release gates. Private archive and artifacts remain private.


## G4 / 008B — 008A CPU optimization validated (2026-12-04)

008A stock handheld hardware log (~305.6 s, 29 normal intervals) confirms native GPU polling reduced intro CPU total from 135% to 40%, worker from 99.8% to 4.7%, actual 50 us requested sleep ~53.04 us. FPS unchanged: intro 4.8–4.9, movie 28, later 1.1–1.4. Heavy menu queue submits average 122–156 ms vs deferred replay 0.42–0.64 ms; intermediate 4.9 FPS at 76–90 draws/frame has ~0.09 ms submissions but ~0.98 s/s accumulated native fence waits. 261 logged native pressure warnings, no fatal crash evident. Distinct phases, not simple CPU/draw-count bottleneck. 008B private commit f338f2d8746b48e6bf31963fcf35c622fbf835ed samples TOP/BOTTOM GPU timestamps every seventh submission if supported, per command-buffer query pool, reads only after existing fence retirement with availability and no WAIT_BIT, logs raw reported-period span and explicit blocking Vulkan fence time; opt out via logs/rex/tt_no_gpu_timestamps.flag. Optional independent tt_batch_primary.flag disables only primary-buffer-end auto-submit using existing SDK policy; absent by default, may stall or increase pressure, remove on regression. No changes to required completion paths, clocks, default render quality or guest CPU optimizations. Timestamp overhead/calibration and batching correctness require real hardware A/B. SDK direct host resolve still invokes original EDRAM dump; not a true fused fast path. Next use timing data to distinguish GPU work from driver waits and choose native submission fixes vs fused resolves; retain 008A. No speedup claimed for 008B before testing.


## 008B independent GPU timestamp contract (2026-12-04)

Private retail CI is blocked by build repository visibility: guard skipped, no retail build attempted. Do not weaken guard or place retail assets, symbols or logs in public repo. Continue game-free work. Added `tt-tegra-gpu-timestamps` synthetic Horizon/NVK smoke probe, using the pinned SDK's actual Vulkan device and dynamically loaded timestamp functions. Checks queue-family timestampValidBits and timestampPeriod, records TOP/BOTTOM pairs around empty commands and 1/16 MiB transfer fills, waits on existing fence (5s limit per sample), checks query availability without WAIT_BIT, masks wrap at valid width, repeats 12 times to verify pool reuse. No guest executable or game data. Logs raw ticks, advertised converted span and host elapsed time separately to tt-gpu-timestamps.log. Timestamp units, overhead and GPU timing correctness remain hardware-unverified; raw timestamp period may require NVK-specific calibration, do not infer bandwidth or GPU utilization from this. No retail workflow/source changed. Public CI compile/link and physical test pending. If probe times out, don't rerun repeatedly; teardown may still wait on driver. After restoring private visibility, dispatch 008B and compare sampled/unsampled builds on matched workloads.


## Mandatory downloadable build contract (2026-12-04)

Maintainer instruction: every successful game build must generate and upload a downloadable NRO, automatically on push or manual dispatch, without an artifact toggle. Retain matching ELF and provenance for profiling. Build repository intentionally public; uploads publicly accessible, maintainer responsible for redistribution authorization. Build workflow commit 6ae35260b5e1633d5bb5077334f6ff15be8281d8 enforces NRO header, nonempty file, both artifact upload IDs and URLs, and summary links; 14-day retention. Failed/cancelled builds are not usable test builds; compile-only SDK checks remain separate. This supersedes earlier private-only and publication opt-in decisions. No runtime changes; 008B rebuild triggered.


## G4 / 008C — controlled primary batching test (2026-12-04)

User's reported flag-on test still reports batch_primary=0 in all three reports; 21.087s engine log, two complete normal intervals, 4.8–4.9 FPS and ~206.7ms frame intervals, 41.97–41.98ms sampled GPU span, 59.91–61.09ms queue submit, 76 logged native pressure warnings. No menu in short capture. Thus no valid A/B yet; exact flag detection failure unknown. 008C build commit 332d3aab87599e29dd46f3cf1da53048f3fe8f6b forces optional primary-end batching on without any flag, reports TT_008C first-use marker and interval/cumulative callback bypass counts (not necessarily submissions saved). Keep 008B as unchanged reference; no changes to required completion paths or clock policy, mandatory downloadable NRO and ELF retained. Test on hardware before declaring speedup or accepting batching; rollback to 008B for stalls or corruption. GPU timestamp conversion still uncalibrated. No raw logs committed.


## G4 / 008D–E — Frame-time development gate (2026-12-04)

008C hardware confirmed forced batching (377 primary-end bypasses incl startup), 1.0 vs 2.9 submissions/frame, but unchanged 206.66–206.81ms / 4.8–4.9 FPS. Queue submit average ~181.6ms vs ~61ms, sampled GPU span ~126.6ms vs ~42ms; no meaningful frame improvement. 1464 draws/frame, nominal scissor coverage 489.4 screens, four resolves, six ownership transfers and 30 transfer draws/frame. 50 logged native pressure warnings in 21s; 16 valid timestamps, zero invalid, conversion not independently calibrated. Reject batching as default, keep 008B reference. User requests prioritizing frametime before lengthy hardware testing. Build commit 08329318c7e028f5d5dd73e9dd442f6cf691b08b adds 008D (default temporary 960x540 guest video-mode request, unchanged host 720p, guest HD flags naturally differ) and manual 008E (existing fragment interlock EDRAM path if supported, normal guest mode, fallback retained). Both derive from 008B and explicitly disable batching regardless of stale flags. 008D may be ignored by title; verify actual surface width and matched frame time. 008E avoids ownership transfers but shader interlock may cost more; no claim of improvement or native renderer completion. No overclock or final quality downgrade accepted. Short intro tests only until frame times improve, then menu and match. Mandatory NRO/ELF uploads remain. Fused resolves, native command generation and shader specialization still outstanding.


## G4 / 008D hardware result and 008E–F (2026-12-05)

User reached actual main menu with rendered 3D background characters; match testing remains blocked by frame time. Engine capture spans 647.544 s without a fatal crash recorded; 774 visible native submission pressure warnings (repeats suppressed). 960x540 guest mode request was logged but intro workload unchanged: 1464 draws at surface pitch 1280–1599, 489.4 nominal scissor screens, 4 resolves, 6 transfers and 30 transfer draws, 206.66–206.93ms. Reject 008D as a speedup. At 76–84 draws/frame later, still ~205ms with the same resolve/transfer counts; movie-only 2 draws, 1 resolve, no transfer draws, 28 FPS. Heavy menu-period windows ~1033ms, 34 resolves, 23 ownership transfers, 86 transfer draws and 979–986ms/s native fence waits; later ~808ms. Native polling stays effective at reducing CPU occupancy, not frame time. Stock clocks and cheap presenter confirmed. Correlation does not isolate GPU work from driver waits. Promote 008E existing interlock EDRAM path as default; original display mode, no forced batching, capability fallback retained. 008F optional independent host-target test enables pinned NVK fragment dependency mode 1 before device init; existing stage/access/layout checks remain, driver hit markers required, upstream did not demonstrate a gain. No intentional image changes; validate on hardware. Audit confirms TryResolveCopyDirectly still calls DumpRenderTargets; not a fused resolve. Native shader and EDRAM architectural work remains. Build commit 305cb58b1d0909f58de40c8946147ce031e9a3e9. Short 20–30s intro captures only until speed materially improves. No raw logs added.


## G4 / 008E hardware result and calibrated 008F (2026-12-05)

008E actual fragment interlock path confirmed, 125.548s engine capture, 75 native pressure warnings (suppression makes this a lower bound), no fatal marker, no full menu/match validation. Warm blocks 4–7 median 195.065ms (~5.1–5.2 FPS) versus ~206.7ms (~4.9 FPS) host targets: only 5.6% improvement; zero conventional RT transfers, 4 resolves, 3 submits, ~880ms/s native waits. Movie regression: 68.63–68.64ms / 14.7FPS versus ~36.1ms / 28FPS; ~50ms blocking Vulkan fence per submission. Reject interlock as default. Upstream mesa-switch commit 7b1eb23106e16a02b78e1bcdd65388062d5dcaaa documents corrected Tegra X1 timestampPeriod = 31.25/19.2 ns; pinned driver reports 1.0ns. Retroactive estimates 008D ~42*1.6276*3=205ms per frame, interlock warm ~38–39*1.6276*3=186–192ms, movie ~41.67*1.6276=67.8ms. Samples are TOP→BOTTOM spans including dependencies/stalls, not exclusive GPU utilization; multiplying means only an estimate. Actual GPU execution/dependency work now stronger candidate than avoidable CPU submit latency alone. Build 96f051f9eca7e727a8baae4933051d8f3d0987af promotes 008F host RT + narrow NVK fragment barrier mode 1, locally corrects timestamp scale only for vendor 10DE/device 0FE0 old 1.0ns report, expects period_ps=1627 and driver hit markers. Mandatory NRO/ELF unchanged. No new clock changes, skipped draws/resolves or quality reductions. Native pressure recovery audited: retains failed work and waits accepted fences; no unsafe bypass. Driver upstream newer SLM fixes noted, not adopted until driver rebuild/patch validation. Prioritize genuine resolve fusion and GPU pass/shader cost analysis. No claim of measured 008F performance before hardware. Keep short tests, allow cold shader compilation to settle.

## G4 / 008F hardware result and native stencil-transfer groundwork (2026-12-05)

008F mode 1 fragment barrier genuinely active (driver first and 1000th hit markers); calibrated timestamp period_ps=1627, 253 total available samples including startup, no invalid or failed pools. Engine capture 105.525s, 90 logged native pressure warnings (suppressed repeats), no fatal marker. Five steady intro intervals median 206.67ms (206.66–206.85ms), 4.8–4.9 FPS, CPU 39%, 3 submits, 4 resolves and ~6 RT transfers/~30 transfer draws. GPU span ~68.3ms/sample, queue submit ~60–61ms. Movie 36.11ms/28FPS restored vs 008E 68.6ms/14.7FPS. Post-movie 84 draws/frame, 205.52–205.55ms, 49 explicit waits totaling ~9.83s/10s. No menu or match performance measured. Same host-target baseline speed: do not credit mode 1 with a meaningful speedup. User noticed smoother intro, plausibly movie recovery; no matched subjective pacing proof. 008F CI 47474831945 succeeded with NRO artifact 15913308134 and matching ELF artifact 15913288478.

Next concrete native replacement: Maxwell lacks shader stencil export; SDK PerformTransfersAndResolveClears clears stencil then draws up to eight bit-mask passes for depth ownership transfers. Upstream Mass Effect's native renderer replaced these with packed stencil compute extraction and buffer-to-image copy (docs/native-renderer.md); its reported gain is not transferable to Table Tennis. New scripts/switch/native/stencil_transfer_1x.comp is a deliberately narrow 1x unscaled depth-to-depth prototype using pinned SDK GetTransferShader address math: 80x16 tile, 2048-tile wrap, delta dest_base-source_base, one uint per four stencil bytes. CPU model test_stencil_transfer_1x.py passed three tests locally including 100k randomized address-equivalence cases, wrap/edge cases and all 256 stencil values. This checks CPU formula and byte packing only, not actual GPU shader execution. Shader compiler unavailable in current container. No live SDK integration, no new NRO generated or requested; 008F remains available. Before enabling: SPIR-V compile/validation, bounded scratch with per-submit retirement, stencil sampled view and image transfer-dst usage support, exact source/dest bounds and ownership rectangle proof, compute-write to transfer-read and depth/stencil layout transitions, preserve depth aspect and no cross-copy ordering regression, fallback for MSAA/aliases/scaling/reconstruction, differential GPU readback smoke probe and measure real eligible transfer frequency. No intentional quality downgrade or clock changes. Do not require another identical slow retail intro test simply to verify these source-only changes.
