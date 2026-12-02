# G3 / 006A — private production codegen

G2 synthetic probes passed on physical Switch, including 005D visual white/green guest swap. Now translate the actual supported retail executable locally. No retail data, derived game code, raw codegen log, game NRO or private build artifacts in public CI. No game boot claim.

## Host kit

Wait for green host-codegen job in Horizon synthetic PPC codegen workflow. Artifact tt-host-codegen-linux-x86_64 contains tt-host-codegen-linux-x86_64.tar.gz. Built from pinned Mass Effect NX SDK 650e14ef109fb0d39bd68ba8d7af61fe459265b8, x86-64-v2. The kit includes local SDK libraries, not system libraries. CI checks relocation and synthetic generation, license notices and checksums. Intended for Ubuntu 24.04 x86-64 (including WSL2 on Windows); not Windows native. May need runtime system packages matching ldd output (Ubuntu 24.04). Use only the trusted artifact from this repository; verify SHA256SUMS. No compiler or devkitPro needed for this phase.

## Procedure

From repo root in Ubuntu 24.04 / WSL2, with git, python3 (3.11+), coreutils and tar installed:

    git pull --ff-only
    mkdir -p .tools
    tar -xzf /path/to/tt-host-codegen-linux-x86_64.tar.gz -C .tools
    (cd .tools/tt-host-codegen && sha256sum -c SHA256SUMS)
    python3 scripts/switch/codegen/prepare_game.py --kit .tools/tt-host-codegen --xex /path/to/your/extracted/default.xex --run-name first

Windows drives are visible under /mnt/c, /mnt/d, etc in WSL. Use extracted default.xex from your own supported USA/Europe disc (Title ID 545407DF), not the ISO itself. The script checks exact known fingerprint, does not modify original file, and refuses overwrites or nonignored output directories. Rerun with a different run-name if needed. No network requests in private script. It stages only the executable and manifest inputs in build/switch-private/first, invokes real production scanner/codegen and writes local codegen.log and compatibility.json. Do not commit or upload generated code, XEX or raw codegen log. Share ONLY compatibility.json (redacted counts/classifications) even if generation fails. If kit fails before report, share terminal error with private paths removed.

## Acceptance and next gate

TT_GAME PASS production-codegen; nonempty sources and init/PCH/func headers. Audit desktop native edits using same body regex/hash algorithm as patch_native.py. Classifications exact-input, already-patched, different, missing, duplicate. No edits applied. Successful generation does not mean compatible native patches, complete game scanning, successful link or playable game. Review report before implementing offline hooks; preserve existing hash validation, no blind offset application or success stubs. Stage 006B private ARM64 game build with minimal offline host, local game data, explicit diagnostics. Stock clocks remain required; no graphics or runtime optimization settings copied blindly from Mass Effect. Root README intentionally untouched.


## Windows procedure (preferred for this project owner)

Download the artifact **tt-host-codegen-windows-x86_64** from a successful run of [Windows native game codegen kit](https://github.com/DaemonArchangel/table-tennis-tegra/actions/workflows/windows-codegen.yml). Keep the downloaded ZIP as-is; both the GitHub outer artifact ZIP and the inner kit ZIP are accepted. In PowerShell from the repository root (Git and Python 3.11+ required):

    git pull --ff-only
    py -3 scripts/switch/codegen/prepare_game.py --kit "$HOME\Downloads\tt-host-codegen-windows-x86_64.zip" --game-root "D:\Games\TableTennis" --run-name first

Replace the example paths with the actual ZIP and extracted game directory containing default.xex. Alternatively use --xex with the executable itself. Already extracted kit directories are still supported. The helper temporarily unpacks the kit, rejects unsafe archive paths, verifies the SDK pin and checksums, verifies the retail executable, runs real codegen and audits the generated output. No manual extraction, Bash, WSL, Docker, compiler or Linux required. Only use trusted CI artifacts; checksums alone are not signatures. Microsoft Visual C++ x64 redistributable may be needed if absent.

Send only build/switch-private/first/compatibility.json. No raw game files, generated code, or raw log. If retrying after a private run directory was created, choose another run name. Do not delete a successful generation: it can be reused for later builds while its generator/manifest/overrides remain compatible. The final private ARM64 build is a separate gate and needs a Windows-compatible toolchain path. Native Windows generator and the simplified ZIP workflow still require CI and real local validation.

## Accepted 006A

Physical user Windows generation succeeded: 16993 functions, 25 exact-input and two different native edits. Preserve the first private run; do not regenerate or apply desktop native edits. See [G3_GAME_BUILD.md](G3_GAME_BUILD.md) for the next gate.
