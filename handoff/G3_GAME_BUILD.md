# G3 / 006B — first private ARM64 compile baseline

006A accepted on user's Windows PC: supported XEX, 16993 generated definitions, 25/27 desktop patch inputs exact. Two differ: tabletennis_pch.h (SDK/platform header and desktop hooks), sub_8235B750 (desktop frame pacing insertion). These are not evidence of translation errors. All edits remain unapplied.

## Current target

scripts/switch/game consumes the existing private generated/default directory, its sources.cmake and PCH, and the pinned Horizon SDK/NVK. It builds a separate tt-tegra-game executable/NRO with a minimal real ReXApp lifecycle, stock Xenos renderer, and boot-stage logging. No copied Mass Effect game hooks, desktop feature dependencies, forced success imports or clock requests. This first baseline deliberately excludes ALL desktop native edits, including offline menu behavior; expect missing functionality and possible startup failures. Reconcile offline hooks in a separate gate after real compile/link. Never skip hash checks to reuse stale offsets.

CI builds the host API object only against the real SDK with an external image descriptor declaration, no retail data or fabricated executable; does not link it, does not validate generated sources and does not claim a game boot. The private target is not yet compiled.

## Developer build contract (not yet a user-ready Windows recipe)

Requires the pinned prepared SDK (650e14ef109fb0d39bd68ba8d7af61fe459265b8), exact validated AArch64 NVK archive from Mesa d4a00ea0ab3f59afb967cc5d779e4263d237bd77 with patch, matching devkitA64/libnx/portlibs, CMake and Ninja. Use the candidate toolchain (supports Windows executable suffixes); validate Windows-specific dependency setup separately. Example configuration, only once those dependencies are available:

    cmake -S scripts/switch/game -B build/switch-private/first/arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<candidate>/tools/switch/cmake/switch-devkitA64.cmake -DREXSDK_DIR=<candidate>/sdk -DREXGLUE_SWITCH_NVK_SDK=<mesa>/opt/devkitpro/portlibs/switch -DTT_GENERATED_DIR=<absolute-path-to-first>/project/generated/default
    cmake --build build/switch-private/first/arm64 --target tt-tegra-game --parallel 4

Never run this with unverified dependencies or upload private build output. Windows native devkitPro and game-independent SDK/NVK preparation are the next infrastructure task; user does not need to install WSL/Docker. Keep the original first directory and generated files. No new user-side task until the toolchain is ready.

Future hardware layout: sdmc:/switch/table-tennis-tegra/tt-tegra-game.nro with extracted game_root/default.xex and all retail assets alongside it. Full application memory, stock clocks. Keep ELF and raw logs private until redacted. Boot log milestones do not indicate a rendered frame.


## Native Windows preparation (006B infrastructure, pending CI)

Use the official devkitPro Windows installer (https://github.com/devkitPro/installer/releases/latest), select Switch Development, and install native CMake and Ninja (no Linux or WSL). The compiler version and target libraries must match the exported NVK artifact; do not mix an unpatched Vulkan portlib with our driver. Install the missing official portlibs locally using the devkitPro package manager if needed, not in GitHub CI. C:/devkitPro and a short repo path without spaces are recommended. The Windows source-build route is not yet proven.

After a successful ordinary Horizon NVK and smoke NRO run, download tt-nvk-sdk and extract to a separate folder such as C:\Projects\tt-nvk-sdk (SOURCE.txt must be directly inside). The artifact contains only the driver, source provenance, licenses and target ABI checksums. The new wrapper reuses existing build/switch-private/first, verifies the report and staged XEX, fetches clean pinned SDK sources on explicit request, applies the existing FFmpeg preparation, and configures/compiles the private target.

    py -3 scripts/switch/build_game.py --mesa-sdk "C:\Projects\tt-nvk-sdk" --devkitpro "C:\devkitPro" --prepare-sdk --configure-only

After successful configure, the same command without --prepare-sdk and --configure-only will compile the private ELF/NRO. No retail material goes to CI. Do not run until the artifact export and host contract succeed; if preflight rejects a version or target library, report the error instead of bypassing it. The report audit is not a full generated-source hash inventory. A successful link is not a boot or gameplay claim.


## 006B — green host contract and optional private hosted build

Ordinary smoke run 46802142581 (job 143190985296) green: retail host object compiled, all probe builds passed, NVK export PASS, artifact tt-nvk-sdk ID 15566869518 (27.8 MB), GCC 15.2.0. User provided the generated ZIP directly in chat; inspected intact, 185 files / 93.7 MB uncompressed, 89 C++ units in declarative sources.cmake (all present), 16993 unique definitions, no explicit REX_UNIMPLEMENTED calls. The two mismatches remain deferred, not blindly edited. User authorized sharing with ChatGPT, not automatic transfer to a GitHub repository; no archive or derived source pushed. Chat execution environment has no devkitA64, Docker or working GitHub network access. To avoid a local compiler installation, prepare an opt-in PRIVATE hosted Actions template (not enabled in public repo), requiring user-owned private repository and explicit placement of generated.zip and trusted tt-nvk-sdk.zip. Guard private repository visibility, pin port and SDK, verify inputs and target ABI, compile with two jobs, upload only private NRO. Template and extraction helper are game-free; no actual retail build or private repository created. Private hosted build remains unverified and must be explicitly chosen by user. Keep local build option unchanged.

See [PRIVATE_ACTIONS.md](PRIVATE_ACTIONS.md) for the opt-in private hosted route.


## G3 / 006B accepted — first private retail ARM64 NRO; G4 / 007A hardware boot pending

Private hosted build succeeded against public port revision 1af7c4c: verified generated input (16993 unique function definitions, 89 C++ units), NVK input, pinned SDK, compiler and target ABI checks, ARM64 compile/link, zero-address _start, NRO packaging and private artifact upload. Terminal marker TT_GAME PASS private-arm64-link. Compressed artifact approximately 15.2 MB. The private repository is the chosen build path; no retail source or NRO transferred to the public repository. No desktop edits applied, no claim of boot or gameplay. First boot: place tt-tegra-game.nro in sdmc:/switch/table-tennis-tegra/, copy full extracted disc contents into game_root/ (default.xex directly inside), use full-memory title override, stock clocks. Keep existing console loader settings initially; if address-space allocation fails diagnose the actual log before changing settings. Start with fresh config/cache, record first visible output, whether app exits/hangs/crashes, and TT_BOOT milestones; collect redacted logs under logs/ including rex_stderr.log and crash report if present. No raw game assets/code/logs in public CI or repo. Do not repeatedly relaunch a crashing build. Next step 007A: actual guest startup evidence, then targeted offline/runtime fixes; no speculative patch application before test.


## G4 / 007A — actual guest starts; reproducible early memory fault

Three physical Switch runs of the first retail baseline: environment, pre-setup, real NVK Tegra X1 device and 1280x720 swapchain, guest arena, read-only game_root mount (61 entries), function table, XEX loaded, runtime ready, guest thread created, RPF reads, graphics interrupt callback and initial pipeline creation all observed. First presentation skipped due to asynchronous placeholder draw; no successful game frame or playable boot confirmed. About 1.6 s after guest creation all three runs fault at identical image-relative PC 0x13f0100 / LR 0x13eff30, same instruction word 0x38604a80, guest FAR 0xcdcdce80, registers containing 0xcdcdcdcd and 0xdddddddd, identical frame chain. Poison-pattern pointer suggests object lifetime/initialization issue, not yet proven. Missing cache: warnings precede fault but pinned SDK explicitly does not register cache:; do not infer causality or hide failure. No change to runtime, caches, graphics, clocks or generated code yet. Original private artifact lacked unstripped ELF (CI retained only NRO); private workflow updated to rebuild original public source revision, compare complete NRO text (excluding header) to original private NRO and observed instruction word, resolve PC/LR/return frames using addr2line and disassemble nearby instructions, retain matching ELF and private diagnostic artifacts for future tests. If text differs, symbol mapping is provisional; no blind patches. Private workflow changes trigger builds on main; no public transfer of retail material or raw logs. Await actual diagnostic CI result before choosing targeted 007B runtime fix; no new hardware test requested for identical rebuild.


## G4 / 007B — exact symbol mapping and narrow constructor experiment

Fourth hardware launch of unchanged baseline repeated 007A fault, same relative PC/LR, fault word, guest address, and frame chain. Diagnostic CI 46813603013 passed exact original/rebuilt NRO text comparison and symbolized crash. Immediate cause: a constructor dereferences an uninitialized resource pointer before the separate binding routine runs; source inspection confirms the byte read selects a transform path. Private build commit b438c867d868665d4599dd177271c77a32137d1c adds an exact-hash-guarded experiment selecting false only for the observed 0xcdcdcdcd poison pointer, without modifying the field or valid pointer loads, plus bounded diagnostics for later actual bindings. This is not a proven final semantic repair: transforms and subsequent pointer use require hardware validation. Default private variant 007B, optional baseline retained; matching ELF and build provenance retained privately, baseline PC symbolization only for baseline. No changes to public generated material, clocks, renderer, VFS or SDK pin. Original generated ZIP unchanged. CI and hardware validation pending. Test once using new NRO, report TT_007B markers and visible output or crash; no regeneration or user toolchain changes.
