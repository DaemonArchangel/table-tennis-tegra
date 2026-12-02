# Table Tennis Tegra — development notes

## 2026-11-29 — Phase 1: preliminary source and dependency audit

Status: research only; no game/runtime source changes, cross-build or hardware tests performed.

### Baseline and objectives
- Table Tennis fork baseline: [4a66af971728044fb41075b796c67fa01f134ddc](https://github.com/DaemonArchangel/table-tennis-tegra/commit/4a66af971728044fb41075b796c67fa01f134ddc).
- Upstream: [ThisIsAkill/Table-Tennis-Linux](https://github.com/ThisIsAkill/Table-Tennis-Linux), derived from [davidptrssvea/Table-Tennis-Rockstar-PC](https://github.com/davidptrssvea/Table-Tennis-Rockstar-PC).
- Original supported disc: USA/Europe retail, title ID 545407DF. Generate game code locally from the user's lawful copy; do not commit XEX, ISO, generated functions or private builds.
- Existing SDK pin in build.sh: ReXGlue v0.10.0, f5337cdc947ff6d4c4196737e2c807a48f2a1fc2. C++23. Preserve desktop reference and existing license notices.
- Target: Horizon OS, original Switch Erista/Mariko, AArch64, devkitA64/libnx, static Mesa NVK/Vulkan, NRO and symbol-bearing ELF. 60 Hz gameplay is a target, not measured performance.
- Runtime candidate: [NebadasSwifty/masseffect-nx](https://github.com/nebadasSwifty/masseffect-nx) at inspected revision [650e14ef109fb0d39bd68ba8d7af61fe459265b8](https://github.com/nebadasSwifty/masseffect-nx/commit/650e14ef109fb0d39bd68ba8d7af61fe459265b8). Version label alone does not prove ABI or codegen equivalence.

### Source findings and migration plan
| Area | Finding / next step |
| --- | --- |
| build.sh | Linux x86-64 and Apple Silicon; split host generation and target cross-build. Keep desktop unchanged. |
| project/cmake/rexglue.cmake | Host SDK discovery and generated-code target; use the target SDK's Switch integration only after comparing generated interfaces. |
| project/CMakeLists.txt | Desktop runtime and GPU plugin staging, C++23, vendored static libchdr, texture hook, TT_GENERATED_OPT. Create conditional static target; defer CHD initially. |
| project/tabletennis_manifest.toml, overrides.toml | Existing function registration and entrypoint evidence are game-specific; retain. |
| project/tools/patch_native.py, native_edits.json | 27 rules (26 functions plus PCH), exact hashes/offsets; fail closed. Baseline generate and patch using pinned host SDK; inspect compatibility with NX runtime. Optimized generator needs validated profile-specific rules or semantic transforms, never disable hash verification. |
| project/src/main.cpp, frame_pacer.cpp, time_now.h, tabletennis_app.h | Audit architecture guards, hooks, monotonic clock and scheduler. Current GPU polling pause defaults to 100 us; frame pacing spins near deadline. Measure on NX. |
| project/src/native_res.cpp | Custom dimensions accepted from 640x360 subject to memory/EDRAM limits; initial diagnostic targets 640x360 and 854x480, 1280x720 as later goal. Verify UI and game timing. |
| project/sdk-overrides/rex_app.cpp | Desktop ISO/CHD and SDL application adapter; prefer extracted game_root and NX startup for first boot. |
| project/sdk-patches | Preserve lighting/exponent correction, audio blocking, removal of register debug overhead, game timing and ARM FP control fix. Replace Linux PROCMAP_QUERY/file-mmap assumptions with NX implementation. Review texture hook and EDRAM extension separately; initially retain original 10 MiB semantics. Full patch-by-patch application audit pending. |

Keep optional network, updates, photo mode, texture packs and desktop UI outside first-boot scope. Audio, input and saves are needed for a playable milestone. For FAT32 avoid requiring a single large ISO; extracted user assets initially.

### Horizon runtime considerations
Mass Effect NX documents full application memory (~3189 MB on its setup), three game-available cores, sparse guest mapping substitutes with 2 MiB granularity, mapping limits, exception stack isolation and vector-state risks, priority 0x3B for time-sliced game threads, and restrictions on direct virtual counter access. Confirm these in our configuration. No desktop mmap, shared GPU plugin or raw cntvct_el0 assumption. The candidate's sdk/cmake/rexglue_switch.cmake provides static NVK linking and NRO packaging. Its toolchain uses Cortex-A57 tuning and libnx-compatible ARMv8-A flags. Do not assume stock-clock 60 FPS: Mass Effect needed substantial renderer changes and is not a comparable benchmark.

### CPU optimization plan (credit: Mass Effect NX and its upstream authors)
Reference: [toolchain](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/docs/toolchain.md), [optimization paths](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/docs/optimization-paths.md), [perf_overrides.toml](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/app/perf_overrides.toml).
- Profile A: correctness baseline, no optional generator transformations. Cortex-A57 target/tune, -ffp-contract=off and -fno-strict-aliasing subject to toolchain audit; no broad fast-math. Keep explicit PPC fused semantics and ARM FPCR/FPSCR behavior.
- Profile B: independently test cr_as_local, xer_as_local, ctr_as_local, non_volatile_as_local, then non_argument_as_local. Inspect control-flow-aware read-before-write, stack probes, split functions and callbacks. ME measured useful improvement; no TT numbers yet.
- Profile C: test direct unhooked calls, preserving all weak/hookable symbols (including native edits). Test LR-store elimination only after auditing all LR consumers and PIC/indirect paths. Evaluate fctiwz_inline with NaN, out-of-range and signed edge cases; D-form address splitting must preserve 32-bit wrap.
- Profile D: selectively test guest memory non-volatile access, explicit synchronization for polling/MMIO/shared state, atomics/reservation/MSR behavior, dcbt prefetch, native NEON and endian optimizations. Never remove volatile/locks globally without proof. A57 ARMv8.0: no assumption of ARMv8.1 LSE atomics or newer extensions.
- Experimental: args_in_registers is off in ME's profile; it did not show clear extra console speed after prior changes. LTO/PGO/function layout likewise low priority based on ME's measurements. Benchmark independently if TT profiling supports it.
- Do NOT copy ME-specific share_registers function addresses, LR keep list, hooks, engine renderer assumptions or native game addresses.
- ME source reports main-thread time roughly 32.4 to 29.1 ms with codegen diet; register-local and nonvolatile-memory experiments had benefits, but these are ME results only, not TT predictions.

### Measurement gates
1. Reproduce desktop reference, generate and verify all 27 patch rules, retain generated-code fingerprints locally.
2. Build minimal NX runtime smoke test; validate guest mappings, allocator, threads, timer, storage, input, audio and static Vulkan.
3. Compile game with conservative profile and capture first entry point, first frame, menus and match.
4. Fixed exhibition fixture, replay/controlled input, same clocks, resolution and cache state, repeat A/B runs. Record guest simulation rate, CPU main/render/audio timings, GPU completion, p50/p95/p99 frame times, resident allocations and crashes; distinguish submitted frames from completed unique frames. 16.667 ms frame budget at 60 Hz. Check score, physics, menu behavior, save/load and long rallies.
5. If necessary trace RAGE/Xenos command streams and investigate shader pretranslation, render-pass reduction and a narrower native renderer. Do not import UE3 hooks.
6. Build locally from game data; distribute game-free source/tools subject to licenses.

### Attribution and license boundaries
- Preserve MIT copyright notices for davidptrssvea and Akhil Moola (ThisIsAkill).
- Credit NebadasSwifty for Mass Effect NX's runtime improvements, documentation and optimization evidence; StevensND / NFSMW-NX for original Horizon adaptation and tooling; Tom Clay and Xenia contributors for ReXGlue.
- [Mass Effect NX third-party notices](https://github.com/nebadasSwifty/masseffect-nx/blob/650e14ef109fb0d39bd68ba8d7af61fe459265b8/THIRD_PARTY_NOTICES.md): SDK BSD-3-Clause, Mesa and shader components under their own permissive licenses, app/tools/tests/installer/docs GPL-3.0. Review individual files before import. Keep separately licensed tools separate where appropriate; no assumption that credit alone meets obligations. Review LGPL FFmpeg/libmspack relinking and source obligations if distributing binaries. Preserve Mesa, XenosRecomp, SIMDe, libnx and other notices.
- No code copied from Mass Effect NX in this audit. The documentation is an original audit, not a relicensing decision.

### Outstanding / blockers
No retail XEX/generated code, devkitA64/Mesa build environment or physical Switch test was supplied to this audit. Individual SDK patch inventory and three-way merge, target compile/link, shader compatibility, and game-specific register/hook analysis still pending. File-level review rather than exhaustive checkout or test run. Runtime selection and proposed performance profiles are provisional engineering decisions.

## 2026-11-29 — G1 patch inventory and candidate comparison

- Enumerated all 30 SDK patches from the repository's exact snapshot 56179df2ccd6ee9942fe6a2967def24b127b2f71; reviewed changed paths and selected hunks in every patch, plus detailed priority hunks and candidate source. See [handoff/SDK_COMPATIBILITY.md](handoff/SDK_COMPATIBILITY.md) ([c85fa5b](https://github.com/DaemonArchangel/table-tennis-tegra/commit/c85fa5b9846c98b47fad4d329a9eb027265190d2)).
- Pinned Mass Effect NX 650e14ef109fb0d39bd68ba8d7af61fe459265b8 already has the texture exponent word-3 fix, event-driven waits and blocking timer queue. Use NX-specific guest memory and exception handling, not desktop POSIX patch replacements.
- 0005, 0006, 0028: all four original hunks uniquely match candidate source and were simulated in memory in order. Proposed minimal overlay: independent guest TV mode, skip debug register metadata work, bulk sequential Type-0 register writes. Neither applied nor compiled. No performance measurements.
- Found unconditional Linux-only API dependencies in pc_settings.cpp, system_link.cpp and tabletennis_app.h; TT_TEXTURE_LOAD_HOOK currently defined unconditionally. Offline host separation must preserve required generated hooks and avoid pretending unsupported functions work.
- Added [scripts/switch/check_sdk_patches.py](scripts/switch/check_sdk_patches.py) ([9a70808](https://github.com/DaemonArchangel/table-tennis-tegra/commit/9a708082d085b828b1b9a23923614ad120e4d4e5)), a non-mutating local pinned-checkout git apply --check reporter. Synthetic Git fixture passed forward/reverse/mismatch, priority failure status, no modifications and dirty rejection. Real checkout Git check unavailable here: DNS prevented git clone; source fetched via GitHub connector.
- G1 inventory complete at source level; actual patch application, dependent patch review, API/ABI verification and G2 build remain pending. No game/runtime code changes. Main README remains empty. Next run helper on clean candidate checkout, then build minimal game-free runtime NRO before game-specific port. Credit retained in matrix.

## 2026-11-29 — G2 game-free runtime probe implementation

- Added scripts/switch/smoke/CMakeLists.txt and main.cpp: separate no-game target using the pinned external SDK's static Xenos/NVK and WindowedApp lifecycle; logs thread/clock, virtual guest alloc/readback/free, physical alias coherence, provider/presenter init, and shutdown. No drawing/surface, audio, HID, full MMIO or game-code test yet.
- Added scripts/switch/build_smoke.py and build_smoke_docker.sh with exact candidate pin, driver provenance and symbol check, compiler/version/archive hash logging, ELF _start-at-zero check and local packaging. No patches applied. Uses unmodified candidate runtime for smoke isolation; existing Linux build unchanged.
- New dependency detail: Mass Effect NX thirdparty fetcher pins upstream ReXGlue c94f5ebdcb3c9d1a460ca48e04f9758448f8d518, distinct from our desktop f5337cdc947ff6d4c4196737e2c807a48f2a1fc2. Mesa Switch d4a00ea0ab3f59afb967cc5d779e4263d237bd77 plus pinned candidate patch. devkitPro Docker image initially floating tag; ID logged, digest pin pending.
- Verified local wrapper copies against committed blob hashes; Python syntax/CLI and synthetic orchestration/preflight tests passed, including invalid revision/dirty tracked files/missing NVK symbol/invalid ELF _start. Shell syntax, usage and mock Docker build/run forwarding passed. C++ target and real CMake integration not compiled. No generated game code or assets used.
- Environment confirmed CMake/Ninja/Git/Python present; Docker/devkitA64 absent; git ls-remote GitHub failed DNS. No real NRO produced. [handoff/G2_SMOKE_TEST.md](handoff/G2_SMOKE_TEST.md) records manual Linux/WSL2 Docker build commands and real hardware acceptance criteria. G1 API/ABI/real patch checks remain outstanding; G2 source drafted only, needs real compile and hardware evidence. User assistance requested for build environment and later OLED test.

## 2026-11-29 — real GitHub Actions patch verification

[Workflow](../.github/workflows/horizon-sdk-check.yml), commit db1ccc61d0011ad8a3a09e66cb3dbf08ace95352, [run 46315534245](https://github.com/DaemonArchangel/table-tennis-tegra/actions/runs/46315534245), job 141511452262: **success**, verified through run status and job logs. Artifact horizon-sdk-audit (15331493380) contains all-patches.json, priority-patches.json and sequence.txt.

- Exact pinned candidate fetched on clean runner; Python and shell syntax checks passed.
- Independent forward applicability: 0002, 0004, 0005, 0006, 0007, 0008, 0009, 0011, 0014, 0015, 0026, 0028, 0029 (13).
- Context mismatch: remaining 17; none reverse-only or ambiguous. Some changes are already superseded (0001, 0021), some depend on earlier patches, and others conflict with Horizon code. Forward applicability does not establish semantic or platform compatibility.
- Priority 0005, 0006, 0028 independently forward-applicable AND successfully applied in sequence in a disposable checkout; git diff --check passed, 2 files changed, 22 insertions, 8 deletions. No modified SDK committed or distributed.
- G1 real patch checks passed; generated-code ABI and offline host API validation remain open. G2 uses pristine pinned runtime first. No C++ build, NRO, or device run in this workflow. Local Mesa driver build is next; do not modify candidate checkout with priority patches before pristine smoke test.

User has configured Kubuntu with a dedicated 480 GB development SSD. The hybrid workflow is CI for basic checks, local workstation for heavier NVK and game code generation, Switch OLED for device tests. Root README untouched.

## 2026-11-29 — CI-first G2 build

Per maintainer request, defer the workstation build and use [Horizon NVK and smoke NRO](https://github.com/DaemonArchangel/table-tennis-tegra/blob/main/.github/workflows/horizon-smoke.yml) on a GitHub-hosted Ubuntu 24.04 runner. Workflow commit 149c96a23d56eadf45ab87ec5dc4684d15209c13; first [run 46316112016](https://github.com/DaemonArchangel/table-tennis-tegra/actions/runs/46316112016) was queued at creation, no outcome verified yet. Runs on workflow-file changes on main or manual dispatch; not on every source commit. Four-hour job timeout, 4 smoke compiler jobs, Mesa optimization level 2, no guest data and no priority overlays applied. Uses pinned candidate and Mesa revisions but inherited devkitPro image tag/Rust nightly are floating; provenance recorded in logs. Deletes selected unused hosted-runner SDKs and disposable Mesa intermediates to free space; no changes to user's workstation. Logs artifact horizon-smoke-logs is intended on success/failure; tt-tegra-smoke artifact only on successful packaging and entry-point verification. Artifacts are short-lived development diagnostics, not a public release. Reuse the local procedure if hosted runner resources or upstream dependencies fail. Before any release review dependency license obligations. Physical OLED test still mandatory; no claim that a NRO has been compiled or executed yet. Root README unchanged.

## 2026-11-29 — initial generated-code ABI header comparison

While G2 CI run 46316112016 is building, compared desktop upstream f5337cdc947ff6d4c4196737e2c807a48f2a1fc2 against Mass Effect NX 650e14ef109fb0d39bd68ba8d7af61fe459265b8 (SDK subdirectory), via pinned GitHub file contents.

- Identical Git blobs: include/rex/ppc/function.h (611a52f41fe92b76759311e1f6af172ccf61cf2b), include/rex/image_info.h (e511437bc389771abef53a1dbceb21af96b1b353), include/rex/ppc.h (63c5ab59e1a1f1572ad3372fea3eb45d178578ea), include/rex/ppc/intrinsics.h (3c2fe09065d089f949314425bd08e09ab5082d68).
- include/rex/ppc/context.h differs: desktop 0ede54262059bff41c8c1f5047602fe406d68e03, NX ebd8e96f9377fbec8c5a2a5d83e8aeeeefae13ca. Compared line content; NX adds diet_ops.h and conditional quiet comparison builtins for CR floating comparisons. No removed unique lines found, no evidence of changed PPCContext member declarations in inspected content. This is not a compiled layout proof. Consider REX_NO_FAST_FCMP for a conservative correctness baseline after inspecting its full guard and runtime consistency.
- include/rex/system/function_dispatcher.h differs: desktop 916f3d6bfa4141cb950f9dbcf5c242ead7684419, NX aeac3f08f0e2bed9524dcbb8d2bc35e1e76d136f. Candidate adds compact indirect dispatch table construction/rebuild declarations; keep optional indirect dispatch off until verified.
- Header-level findings are encouraging for baseline generated code compatibility but do not establish layout, generated PCH or hook correctness, FP environment, or function dispatcher behavior. Compare effective Linux-patched SDK as well; actual generated code and compile-time sizeof/alignof/offsetof checks still required.
- User requests testing-only workflow for now: CI handles compilation; no workstation build requested. G2 run in progress at inspection, no NRO artifact yet.

## 2026-11-29 — first G2 CI failure and repair

Run 46316112016, job 141513247720, completed SDK fetch/dependency preparation and all 1234 Mesa cross-build tasks, then failed at upstream mv of Docker-root-owned libvulkan_merged.a into the SDK output tree (Permission denied). Earlier nonfatal bfd LLVM gold plugin warnings (Rust nightly 1.102.0 / LLVM 23.1.6 versus reader LLVM 14.0.6) occurred while generating loaderless libvulkan; final linking has not happened. Do not assume those warnings harmless or change Rust without evidence. No NRO produced. Logs artifact 15332228378.
CI fix d937fa7 followed by quoting correction 9e3d548: run upstream Mesa helper with sudo on the disposable hosted runner, restore ownership of only Mesa source/output directories, verify archive nonempty, patched nvk_switch_draw symbol and archive member inventory; retain nm diagnostics. Intermediate d937fa7 run failed due to malformed shell quoting introduced by replacement; corrected workflow read back from GitHub. No runtime or game source changes. New CI run 46317577299; build/hardware still unverified. User testing-only workflow unchanged.

## 2026-11-29 — G2 Mesa packaging passes, FFmpeg config missing

Run 46317577299 (job 141517902551) passed Mesa compile, archive packaging, patched marker check, archive inventory, cleanup and full CMake configure for switch-arm64 (GCC 15.2, CMake 3.31.6). Archive SHA256 9890273f08f54050b7cedd44db5eea65093e91afaa0907c5dd524aadacb18c9d. First C++/C build halted at FFmpeg adler32.c: fetched config.h line 28 #error "no config"; subsequent duplicate math declarations are cascades. No NRO, final driver link or hardware validation. Log artifact 15333620436.
Fetched FFmpeg gitlink 0604b464c7cb4ebc94940cf1f324a3b26b87717c config.h blob b6a504a887f5c933eddfb68d88c906e9f41de323 has no Horizon branch. Candidate already carries config_switch_aarch64.h and config_masseffect_wmv3.h. prepare_sdk.py (9b4b05d) selects these on __SWITCH__ + __aarch64__, preserving desktop branches, checks exact blob hashes and pinned SDK revision; no fake Linux macro or codec disabling. Workflow c1da6c3 invokes preparation after dependency fetch and adds exact-key Mesa archive cache (source pins, devkitPro base image ID, O2, epoch v1) saved after archive validation, before smoke compile. Cache contains only open-source driver archive and provenance, checks SHA256 on restoration. Rust nightly and other Docker dependencies still float on a fresh cache miss; cache is not full reproducibility or proof of linkage. Local manual route must also invoke prepare_sdk.py after dependency fetch. New run 46321939762; outcome not yet established. No clock or game source changes. Confirmed has_presentation() is present in candidate graphics system. User remains testing-only, no local compilation requested.

## 2026-11-29 — runtime compilation passes; driver link rejected

Run 46321939762 (job 141531816134) passed FFmpeg config preparation, Mesa build/packaging/checksum and cache save, and all compilation/static library steps through 548/549. Final executable link 549/549 failed: ld skipping incompatible libvulkan.a, cannot find -lvulkan. No NRO. Logs artifact 15335236725. Cached driver SHA256 b515496565b5d9fdea83eef5a71daf9f65751e555b1ef11427e6aaffce172ace. Root-cause hypothesis based on inspected pinned Mesa sources: rustc-switch-wrapper.sh leaves RUST_TARGET unset on Docker Linux; its native fallback strips the cross linker, and build-switch.sh does not set MESA_SWITCH_RUST_TARGET. Upstream build-unified.sh explicitly defaults to aarch64-unknown-linux-gnu. Reference Mass Effect build used native ARM64 macOS, unlike x86-64 GitHub runner. Mixed x86-64 Rust and ARM64 C objects likely; not yet proven by archive inspection. Earlier LLVM warnings alone do not establish architecture or linkage failure.
Workflow 05f9d42 applies pinned patch first, adds rustup target add aarch64-unknown-linux-gnu and MESA_SWITCH_RUST_TARGET environment to disposable Mesa Docker.rust, switches to v2-aarch64-rust cache key. Restores v1 cache solely to log ELF machine counts and discard it, validates every ELF machine reported by readelf and requires AArch64 on newly built/restored driver, alongside symbol/checksum gates. No change to runtime/game source, no clock changes. Final linking and hardware behavior still unknown; Linux-target Rust std may require further Horizon compatibility work. New run 46331154358. CI-only, no user build required.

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
