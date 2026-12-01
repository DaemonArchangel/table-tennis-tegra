# G2 — game-free Horizon runtime smoke test

Last update: 2026-11-29. Implementation drafted, not cross-compiled or run on Switch.

## Scope and provenance

This diagnostic app is intentionally independent of the Table Tennis disc, generated PPC functions and game patches. It consumes the pinned external Mass Effect NX SDK instead of copying its application or tools. It uses the SDK's static Xenos registration, Horizon windowed-app startup/shutdown and ELF-to-NRO packaging. SDK and toolchain/driver code retain upstream licenses; the new probe and build wrappers are MIT. Credit NebadasSwifty, StevensND/NFSMW-NX, Tom Clay and Xenia contributors, danfromtico and Mesa contributors, davidptrssvea and Akhil Moola (ThisIsAkill). No Mass Effect game data is needed.

| Dependency | Pin/status |
| --- | --- |
| Mass Effect NX | 650e14ef109fb0d39bd68ba8d7af61fe459265b8 |
| Candidate third-party fetcher | Its tools/fetch_thirdparty.py uses ReXGlue c94f5ebdcb3c9d1a460ca48e04f9758448f8d518; this differs from Table Tennis desktop build.sh's f5337cdc947ff6d4c4196737e2c807a48f2a1fc2. Do not interchange without API/codegen audit. |
| Mesa Switch | danfromtico/mesa-switch d4a00ea0ab3f59afb967cc5d779e4263d237bd77 + pinned candidate mesa/mesa-switch-masseffect.patch; default upstream Mesa optimization 2 |
| devkitPro | Upstream devkitpro/devkita64:latest for initial experiment; image ID and actual compiler logged; not yet reproducibly pinned by digest |
| CMake | >=3.25, Ninja, Python >=3.9, Git, glslang-tools; upstream Mesa script also requires Docker |

The smoke build uses the **unmodified** candidate runtime first. It intentionally does not apply Table Tennis priority patches yet. G1 patch checks, game ABI comparison and G2 runtime bring-up are distinct gates.

## What the source actually probes

- Creates and joins a C++ worker, exercises a short sleep and monotonic time advancement.
- Calls rex::memory::Memory::Initialize, allocates 4 KiB guest virtual memory, fills/verifies bytes, frees it.
- Allocates 4 KiB physical guest memory, translates the allocated alias to its backing, checks read and write coherence across those two views, frees it. This is not exhaustive validation of every mirrored region or MMIO behavior.
- Loads the statically linked Xenos graphics plugin and initializes the Vulkan provider/presenter via SetupPresentation.
- Shuts down graphics and guest memory and uses the upstream process exit lifecycle. A successful terminal log marker is written only after these shutdown steps.
- Flushes each stage to tt-smoke.log under the SDK's log directory. No game, networking, intentional clock changes, draw/WSI surface, input, audio, or injected fault tests. The SDK's own startup is inherited; audit any clock/profile configuration before enabling title-specific settings.

Files: [smoke source](../scripts/switch/smoke/main.cpp), [CMake target](../scripts/switch/smoke/CMakeLists.txt), [native build driver](../scripts/switch/build_smoke.py), [Docker wrapper](../scripts/switch/build_smoke_docker.sh).

## Local validation performed

The execution environment has CMake 3.31.6, Ninja, Python 3.13.5 and Git 2.47.3. It lacks devkitA64 and Docker; git ls-remote to GitHub failed DNS resolution. A local copy of each wrapper was verified against the committed Git blob SHA:
- build_smoke.py 09cf0c8f410be176e069aa6db334f2cffc0ebe50: Python bytecode compile, CLI, invalid jobs, mocked configure/build command execution, revision mismatch, tracked modification, absent patched NVK symbol and invalid _start rejection passed.
- build_smoke_docker.sh 04d1d8f88003aa68b6d0778eec4533cbcf62ab40: bash -n, missing argument rejection, mocked image build and docker run argument forwarding passed.

Mocked output files are fixtures only, not real ELF/NRO files. C++/CMake integration was inspected against pinned SDK headers and helpers but remains uncompiled. No hardware test has taken place. Do not mark G2 passed.

## Manual build (Linux / WSL2)

Run inside Linux, or WSL2 Ubuntu with working Docker integration. Use a Linux filesystem (e.g. ~/tt-tegra-dev), not /mnt/c, to avoid symlink/permission problems. Install Git, Python 3 and Docker using their official instructions. Ensure sufficient disk space: the upstream Mesa build alone uses substantial space (its script estimates about 15 GB), plus Docker images and SDK build intermediates. The wrapper uses the official devkitPro container, so a separate native devkitPro install is not required.

Start in a new directory, or reuse clean clones and pull the Tegra main branch explicitly:
```sh
set -o pipefail
mkdir -p ~/tt-tegra-dev
cd ~/tt-tegra-dev
git clone https://github.com/DaemonArchangel/table-tennis-tegra.git
git clone https://github.com/nebadasSwifty/masseffect-nx.git
git -C masseffect-nx checkout --detach 650e14ef109fb0d39bd68ba8d7af61fe459265b8
cd table-tennis-tegra
# Before populating thirdparty: helper requires a clean candidate tree.
python3 scripts/switch/check_sdk_patches.py ../masseffect-nx | tee sdk-audit.json
python3 scripts/switch/check_sdk_patches.py ../masseffect-nx --priority-only
```
If the priority check fails, keep the diagnostic report and stop before applying any patches. The smoke app itself needs the pristine runtime, not the three patches. Prepare the upstream dependencies only after preserving the audit:
```sh
python3 ../masseffect-nx/tools/fetch_thirdparty.py
# Fresh Mesa checkout/build directories outside both repositories.
SRC="$HOME/tt-tegra-dev/mesa-switch-src" OUT="$HOME/tt-tegra-dev/mesa-sdk" \
  bash ../masseffect-nx/mesa/build_mesa_docker.sh 2>&1 | tee mesa-build.log
# Build first the CMake configuration, then the full NRO.
bash scripts/switch/build_smoke_docker.sh ../masseffect-nx ../mesa-sdk --configure-only \
  2>&1 | tee smoke-configure.log
bash scripts/switch/build_smoke_docker.sh ../masseffect-nx ../mesa-sdk --jobs 4 \
  2>&1 | tee smoke-build.log
```
The upstream Mesa helper downloads and builds its own dependencies; its Rust nightly and container tags are not fully pinned yet. Preserve its output and build logs. Never treat a pre-existing archive as valid without checking provenance and the expected patched NVK symbol. The Tegra build script records the archive hash, versions, exact CMake invocation and NRO hash and rejects a nonzero _start layout. Optional native devkitPro path: run python3 scripts/switch/build_smoke.py --candidate ../masseffect-nx --mesa-sdk ../mesa-sdk directly in a properly configured host.

Expected local output on successful cross-build:
- build/switch-smoke/tt-tegra-smoke.nro
- build/switch-smoke/tt-tegra-smoke (unstripped ELF; retain locally)
- companion NACP/stripped ELF intermediates.

Do not deploy if the build script exits nonzero. Keep logs and binaries local until distribution/license obligations are reviewed; a game-free probe is not automatically exempt from third-party license obligations.

## Hardware test (only after a successful build)

1. Copy only tt-tegra-smoke.nro into sdmc:/switch/tt-tegra-smoke/ on the SD card. Keep the unstripped ELF on the development PC.
2. On the modded original Switch, use full application-memory homebrew launch (title override), not Album applet mode. Keep the console at normal system-selected clocks; no sys-clk setup or overclock required.
3. Launch the probe. It runs once then requests orderly process exit. No visible game or graphics test screen is expected. If it hangs or crashes, report the last log stage and any Atmosphere report; do not repeatedly relaunch a crashing build.
4. Retrieve sdmc:/switch/tt-tegra-smoke/logs/rex/tt-smoke.log and rex_stderr.log (plus rex_crash.log if present). If the expected directory is missing, check sdmc:/switch/tt-smoke.log and stderr for the upstream fallback path. Report firmware, Atmosphere version, model, handheld/docked state and whether title override was used. Share logs only after removing sensitive information.
5. A valid terminal marker is TT_SMOKE PASS smoke-complete, preceded by successful thread-clock, virtual-alloc-readback-free, physical-alias-readback-free, nvk-provider-presenter-init, graphics-shutdown and memory-shutdown markers. This is preliminary G2 evidence, not validation of gameplay. Test repeat launch separately.

## Next work after first result

Fix compiler/linker issues from actual logs; check API/ABI for generated PPC code. Add separate Vulkan surface/draw/present, HID, audio, guest MMIO, extended mirror, timer/cancellation and controlled diagnostics probes; compare desktop fixture. Complete G1 patch checks before applying 0005/0006/0028. No codegen optimizations enabled. Update DEVNOTES.md and HANDOFF.md with every real build and on-device outcome.

## CI audit update

Run [46315534245](https://github.com/DaemonArchangel/table-tennis-tegra/actions/runs/46315534245) succeeded, including sequential application of the three priority patches. The manual audit steps above can now be skipped for the exact unchanged revisions, or repeated locally. Keep the candidate pristine for G2. Kubuntu workstation is available with a separate 480 GB development SSD; actual filesystem mount path and host Docker verification still need local confirmation. Next build the pinned Mesa SDK and configure the probe using the documented wrappers. The default build directory is inside the Tegra repository; Docker's own image store may be on the OS drive, so check its free space independently.

## 2026-11-29 — CI-first G2 build

Per maintainer request, defer the workstation build and use [Horizon NVK and smoke NRO](https://github.com/DaemonArchangel/table-tennis-tegra/blob/main/.github/workflows/horizon-smoke.yml) on a GitHub-hosted Ubuntu 24.04 runner. Workflow commit 149c96a23d56eadf45ab87ec5dc4684d15209c13; first [run 46316112016](https://github.com/DaemonArchangel/table-tennis-tegra/actions/runs/46316112016) was queued at creation, no outcome verified yet. Runs on workflow-file changes on main or manual dispatch; not on every source commit. Four-hour job timeout, 4 smoke compiler jobs, Mesa optimization level 2, no guest data and no priority overlays applied. Uses pinned candidate and Mesa revisions but inherited devkitPro image tag/Rust nightly are floating; provenance recorded in logs. Deletes selected unused hosted-runner SDKs and disposable Mesa intermediates to free space; no changes to user's workstation. Logs artifact horizon-smoke-logs is intended on success/failure; tt-tegra-smoke artifact only on successful packaging and entry-point verification. Artifacts are short-lived development diagnostics, not a public release. Reuse the local procedure if hosted runner resources or upstream dependencies fail. Before any release review dependency license obligations. Physical OLED test still mandatory; no claim that a NRO has been compiled or executed yet. Root README unchanged.

## 2026-11-29/30 — confirmed mixed-architecture NVK and host Rust isolation

Run 46331154358 (job 141561033675) restored the rejected v1 archive for diagnosis: readelf counted 657 AArch64 and 1,095 x86-64 ELF members, confirming the previous linker's rejection. Explicit aarch64-unknown-linux-gnu target was accepted, but the build then failed at task 878/1234, native paste proc-macro shared library: host cc received -mfix-cortex-a53-843419. The pinned build-switch.sh adds /usr/local/libexec (cross rustc wrapper) to PATH during cross configure and Ninja build, so unqualified native rustc also selected the ARM target. Logs artifact 15337949314. No new cache or NRO.

Fix dfc37aa: keep the cross compiler and bindgen absolute paths in switch_cross_file.txt, remove /usr/local/libexec from both cross-stage PATH assignments, supply a native Meson machine file with /root/.cargo/bin/rustc explicitly, and syntax-check the modified disposable build script. Preserve exact ARM64 target for Switch staticlibs, native x86-64 for proc macros. Cache epoch v3-split-rust, old v1 remains diagnostic only. No game/runtime code or clock changes. New run 46342559266 in progress/unverified at edit. Full driver architecture check and final linker verification still mandatory; AArch64 Linux Rust std may introduce additional Horizon ABI/dependency issues. Prior ReXGlue runtime/FFmpeg compiled through final link in run 46321939762. No manual tester action until NRO artifact verified. Local manual Mesa procedure now needs the same host/target isolation on x86-64, prefer CI. Credit inherited Mesa and Mass Effect NX implementation; only temporary build-script adjustments.


## 2026-12-01 — Test 001 physical hardware PASS

User supplied tt-smoke.log and rex_stderr.log from Switch OLED. Smoke version 0.1.0 reached `TT_SMOKE PASS smoke-complete`. All seven PASS markers: thread-clock, virtual-alloc-readback-free, physical-alias-readback-free, nvk-provider-presenter-init, graphics-shutdown, memory-shutdown, smoke-complete. stderr: SaltyNX raised process session cap 1 / 5; NVK non-conformance warning. No surface, draw, audio, HID or guest GPU test performed, explicitly stated by probe. Firmware, clock settings and launch mode not independently confirmed by logs. G2 initial runtime smoke passed; next isolate surface/swapchain and visible rendering/presentation. Retain existing integration rather than restart. Proposed Table-Tegris name not yet applied. No game execution or performance claim.
