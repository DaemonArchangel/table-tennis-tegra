# G1 — Horizon SDK patch compatibility matrix

Date: 2026-11-29. Table Tennis source snapshot [56179df](https://github.com/DaemonArchangel/table-tennis-tegra/tree/56179df2ccd6ee9942fe6a2967def24b127b2f71); candidate [Mass Effect NX 650e14e](https://github.com/nebadasSwifty/masseffect-nx/tree/650e14ef109fb0d39bd68ba8d7af61fe459265b8). Existing desktop SDK: ReXGlue v0.10.0 f5337cdc947ff6d4c4196737e2c807a48f2a1fc2.

**Scope:** complete directory enumeration and source review of all 30 patch files (paths and selected change excerpts; full hunks for priority changes), plus targeted candidate source comparisons. This is not a three-way merge, exhaustive API/ABI validation or a build. Direct git clone failed in the execution environment due to DNS/network restrictions. GitHub connector supplied exact revision files. No third-party source imported or patched on disk.

## Patch-by-patch disposition

Evidence labels: **verified** = corresponding candidate implementation inspected; **exact context** = all original hunk lines found once in fetched candidate source, checked in memory in application order 0005, 0006, 0028; **provisional** = classification from original patch and platform requirements, candidate equivalence unproven. Do not interpret these as git apply or compilation results.

| Patch (existing project/sdk-patches/) | Affected area | Horizon disposition | Evidence / acceptance check |
|---|---|---|---|
| 0001-spirv-texture-exp-adjust-word | SPIR-V texture fetch | Already present; skip duplicate | **Verified:** word 3 signed extract, bits 13:18; compare arena/player lighting against desktop. |
| 0002-renderdoc-only-when-injected | RenderDoc / dlopen | Desktop-only; omit on NX | Provisional: ensure no dynamic RenderDoc dependency. |
| 0003-posix-waitmultiple-no-spin | WaitMultiple, audio waits | Keep NX event-driven implementation instead | **Verified:** threading_posix.cpp has thread_wait_blocking=true, APC wake hints/safety slices. Test wait-any/all, timeouts, APC and audio CPU time. |
| 0004-linux-queryprotect-procmap-query | Linux memory permission lookup | Replace with NX guest-memory implementation | **Verified:** memory_switch.cpp QueryProtect delegates to RexGmQueryProtect; exception layer tracks mappings. Test mirrors, protection, MMIO and fault rate. |
| 0005-video-mode-ignores-window-size | Guest TV mode | Priority candidate overlay | **Exact context:** 2 hunks at candidate lines 42, 60 (second after first in-memory edit). Verify stable guest 720p/16:9 independently of physical output and resolution hooks. |
| 0006-skip-debug-register-lookup | GPU hot-path register metadata | Priority candidate overlay | **Exact context:** one hunk at line 367. Keep volatile WAIT_REG_MEM write. Check log-level declaration/link and debug semantics. |
| 0007-sdl-report-rumble-support-and-failures | SDL input driver | Reimplement via NX HID/input driver | Provisional: capability reporting and controller vibration test. |
| 0008-fidelityfx-headers-only-without-runtime | CMake FidelityFX | Omit initially | Provisional: no temporal FSR runtime required for first frame; check static build dependencies. |
| 0009-system-link-networking | XSocket, XAM, profiles | Defer | Provisional: offline guest stubs/handlers and hooks must remain coherent. |
| 0010-online-play | XSocket, XAM | Defer | Provisional: no external matchmaking at first boot. |
| 0011-shm-unlink-right-after-create | POSIX memory file lifetime | Not applicable to NX mappings | Provisional: verify no POSIX shm allocation in NX branch; test repeated launches/cleanup. |
| 0012-online-quality | XSocket status / latency | Defer | Provisional: requires network stack/UI feature gating. |
| 0013-online-redundancy | XSocket duplication / loss | Defer | Provisional: requires networking validation. |
| 0014-report-unhandled-faults | POSIX exception handling | Retain NX handler rather than transplant | **Verified:** NX exception_handler_switch.cpp has per-thread slots and its own handler path. Test fatal fault reporting and symbolization. |
| 0015-live-display-effects | IGraphicsSystem/Presenter vtable | Defer or adapt; host API blocker | **Verified:** NX graphics interface lacks SetSwapPostEffectByName; Table Tennis app calls it. Gate caller and UI first, merge API consistently if restored. |
| 0016-display-brightness | Vulkan gamma ramp | Defer | Provisional: use stock gamma; validate lighting and gamma separately. |
| 0017-texture-load-hook | IGraphicsSystem/texture cache | Defer; explicit API blocker | **Verified:** candidate graphics interface lacks SetTextureLoadHook. Guard TT_TEXTURE_LOAD_HOOK; use original Xbox prompts initially. |
| 0018-match-list-host-address | XAM/XSocket session addresses | Defer | Provisional: network stack dependency. |
| 0019-spectate-match-session | XAM/XSocket sessions | Defer | Provisional: network stack dependency. |
| 0020-voice-chat | XSocket/audio capture / voice_chat.h | Defer; host API blocker | Provisional: tabletennis_app.h includes voice_chat.h; omit or guard related code, no voice/network service. |
| 0021-timer-queue-blocking-wait | Timer queue / disruptorplus | Already superseded; keep candidate timer | **Verified:** NX uses condition-variable/jthread queue, blocks when idle. Test timer ordering, cancellation, repeat callbacks and shutdown. |
| 0022-ranked-leaderboards | Ranked API / XAM | Defer; host API blocker | Provisional: pc_settings.cpp and system_link.cpp directly call ranked API; offline build needs feature separation. |
| 0023-texture-packs | Texture replacement, cache | Defer | Provisional: avoid extra allocations and disk I/O; test original textures. |
| 0024-gpu-frame-time-and-stats | Vulkan timestamps, counters, gpu_frame_time API | Adapt after first frame; host API blocker | Provisional: pc_settings.cpp includes gpu_frame_time.h and calls LastMs(); use candidate profiler or guard settings UI. Distinguish submissions and completed work. |
| 0025-larger-edram | Xenos EDRAM layouts / SPIR-V resolves | Defer | Provisional: retain 10 MiB; native_res.cpp falls back to 2048 tiles if flag missing. Validate 720p and lower diagnostic resolutions. |
| 0026-integer-scaling | Presenter shaders and effects | Defer | Provisional: use stock bilinear; no need for desktop-specific integer presentation. |
| 0027-async-submission | Vulkan command processor, shared memory, queue ordering | Benchmark later, not in first overlay | Provisional: touches submission/fences/wait paths, dependent on prior stats patch; default true on desktop, potentially conflicts with NX driver ordering and resource lifetimes. |
| 0028-bulk-type0-register-writes | PM4 consecutive register writes | Priority candidate overlay | **Exact context:** one hunk at line 768 after 0006. Candidate already has WriteRegisterRangeFromRing. Test packet bounds, scratch writebacks, register side effects, repeated register path and shader constants. |
| 0029-prefer-gpu-warn-software-vulkan | Desktop physical-device selection | Omit initially | Provisional: static NVK target; verify selected driver and clean failure on unsupported device. |
| 0030-integer-scaling-log | Presenter logging | Defer with 0026 | Provisional: optional diagnostic, not necessary for first frame. |

### High-priority result

First narrow overlay candidates: **0005, 0006, 0028**. All four hunks had exactly one full old-context match in the pinned source, and the replacements were simulated in memory. None has been applied to the repo or built. 0001 and 0021 need no duplicate patches; 0003, 0004 and 0014 should use candidate platform-specific logic. Do not apply all 30 patches blindly.

0006 removes release-mode debug metadata lookups; 0028 routes sequential Type-0 register writes through the existing bulk path. Both reduce CPU work on the GPU command thread, not the recompiled PPC simulation thread. No numerical performance claim for Table Tennis is available. Register-localized codegen remains a later, separately tested profile.

## Source-level host ABI blockers

- project/src/pc_settings.cpp directly includes rex/system/gpu_frame_time.h, rex/system/ranked.h and rex/system/xsocket.h; calls LastMs, GetOnlineStatus and ranked APIs.
- project/src/system_link.cpp directly includes ranked/xsocket headers and calls ranked and net APIs.
- project/src/tabletennis_app.h includes rex/system/voice_chat.h and calls SetSwapPostEffectByName.
- project/src/button_prompts.cpp guards SetTextureLoadHook behind TT_TEXTURE_LOAD_HOOK; existing CMake defines this unconditionally. Disable the feature in the first NX target instead of changing the SDK vtable just to compile.
- project/src/native_res.cpp queries edram_tile_limit by name and has a 2048 tile fallback. This does not prove every native-resolution hook is compatible.
- Original generated code can reference game-side hook functions even when desktop source files are omitted. Inventory all generated references, native_edits.json and exported function declarations before splitting sources. Do not silently replace behavior with success-return stubs. Offline behavior must be explicit.
- Guest ABI remains unvalidated: compare PPCContext sizes/alignment/layout, FP state, macros, dispatch/export signatures, weak hooks, PCH and static library registration. Codegen options off for first baseline.

## Reproducible local audit helper

[scripts/switch/check_sdk_patches.py](../scripts/switch/check_sdk_patches.py) checks each original patch independently in both directions via git apply --check against sdk/ inside a clean, exact pinned candidate checkout. It emits JSON with SHA-256, state and diagnostic stderr. It never applies a patch or writes candidate files. --priority-only exits nonzero unless the three selected overlays are forward-applicable. Independent checks can report mismatch when a patch depends on earlier patches; reverse applicability is not proof of semantic equivalence.

From a Tegra checkout (requires Git, Python 3, network access for cloning):
```sh
git clone https://github.com/nebadasSwifty/masseffect-nx.git ../masseffect-nx
git -C ../masseffect-nx checkout --detach 650e14ef109fb0d39bd68ba8d7af61fe459265b8
python3 scripts/switch/check_sdk_patches.py ../masseffect-nx > /tmp/tt-sdk-audit.json
python3 scripts/switch/check_sdk_patches.py ../masseffect-nx --priority-only
```

Tested the helper locally using a synthetic Git repository with a nested sdk/CMakeLists.txt: forward, reverse, mismatch classification, priority failure exit, clean status after checks and dirty-checkout rejection passed. Real candidate git apply checks remain pending due to network/DNS limitations. Do not treat source matching as equivalent to git apply or a build.

## Remaining G1 → G2 work

1. Obtain clean full checkouts, run helper, review dependent-patch conflicts, then apply only the priority set in a separate candidate work branch if checks pass. Keep original patch authorship/notices. Verify SDK log_level declaration and bulk-write side effects before compile.
2. Compare generator/runtime ABI and generated PCH. Compile no-game Horizon runtime smoke target with pinned static NVK/devkitA64. Do not require proprietary game assets for this gate.
3. Add explicit Horizon offline host feature selection (no network/updater/optional desktop overlays), retaining required game hooks and native hash checks. Verify CMake static linking; keep desktop unchanged.
4. Generate user-owned game code locally with pinned desktop generator and verify all 27 native rules. Compare to NX ABI before enabling optimizers.
5. Record exact build commands and versions, test results and blockers in DEVNOTES.md, update handoff/HANDOFF.md. G1 remains partial until API/ABI and real patch checks pass.

Credit: davidptrssvea and Akhil Moola (ThisIsAkill) for the game and Linux patch series; Tom Clay and Xenia contributors for ReXGlue; NebadasSwifty and StevensND/NFSMW-NX for the Horizon runtime and performance research. Preserve individual MIT/BSD/GPL and other notices. No Mass Effect application or tool source copied here; audit helper is original.

## 2026-11-29 — real GitHub Actions patch verification

[Workflow](../.github/workflows/horizon-sdk-check.yml), commit db1ccc61d0011ad8a3a09e66cb3dbf08ace95352, [run 46315534245](https://github.com/DaemonArchangel/table-tennis-tegra/actions/runs/46315534245), job 141511452262: **success**, verified through run status and job logs. Artifact horizon-sdk-audit (15331493380) contains all-patches.json, priority-patches.json and sequence.txt.

- Exact pinned candidate fetched on clean runner; Python and shell syntax checks passed.
- Independent forward applicability: 0002, 0004, 0005, 0006, 0007, 0008, 0009, 0011, 0014, 0015, 0026, 0028, 0029 (13).
- Context mismatch: remaining 17; none reverse-only or ambiguous. Some changes are already superseded (0001, 0021), some depend on earlier patches, and others conflict with Horizon code. Forward applicability does not establish semantic or platform compatibility.
- Priority 0005, 0006, 0028 independently forward-applicable AND successfully applied in sequence in a disposable checkout; git diff --check passed, 2 files changed, 22 insertions, 8 deletions. No modified SDK committed or distributed.
- G1 real patch checks passed; generated-code ABI and offline host API validation remain open. G2 uses pristine pinned runtime first. No C++ build, NRO, or device run in this workflow. Local Mesa driver build is next; do not modify candidate checkout with priority patches before pristine smoke test.

## 2026-11-29 — initial generated-code ABI header comparison

While G2 CI run 46316112016 is building, compared desktop upstream f5337cdc947ff6d4c4196737e2c807a48f2a1fc2 against Mass Effect NX 650e14ef109fb0d39bd68ba8d7af61fe459265b8 (SDK subdirectory), via pinned GitHub file contents.

- Identical Git blobs: include/rex/ppc/function.h (611a52f41fe92b76759311e1f6af172ccf61cf2b), include/rex/image_info.h (e511437bc389771abef53a1dbceb21af96b1b353), include/rex/ppc.h (63c5ab59e1a1f1572ad3372fea3eb45d178578ea), include/rex/ppc/intrinsics.h (3c2fe09065d089f949314425bd08e09ab5082d68).
- include/rex/ppc/context.h differs: desktop 0ede54262059bff41c8c1f5047602fe406d68e03, NX ebd8e96f9377fbec8c5a2a5d83e8aeeeefae13ca. Compared line content; NX adds diet_ops.h and conditional quiet comparison builtins for CR floating comparisons. No removed unique lines found, no evidence of changed PPCContext member declarations in inspected content. This is not a compiled layout proof. Consider REX_NO_FAST_FCMP for a conservative correctness baseline after inspecting its full guard and runtime consistency.
- include/rex/system/function_dispatcher.h differs: desktop 916f3d6bfa4141cb950f9dbcf5c242ead7684419, NX aeac3f08f0e2bed9524dcbb8d2bc35e1e76d136f. Candidate adds compact indirect dispatch table construction/rebuild declarations; keep optional indirect dispatch off until verified.
- Header-level findings are encouraging for baseline generated code compatibility but do not establish layout, generated PCH or hook correctness, FP environment, or function dispatcher behavior. Compare effective Linux-patched SDK as well; actual generated code and compile-time sizeof/alignof/offsetof checks still required.
- User requests testing-only workflow for now: CI handles compilation; no workstation build requested. G2 run in progress at inspection, no NRO artifact yet.
