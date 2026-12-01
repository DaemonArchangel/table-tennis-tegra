# Test 004B — actual synthetic PPC code generation

Stage 1: Linux host generator build and original synthetic input generation. Stage 2: cross-compile unedited generated C++ into separate NRO and test register/memory outcomes on Switch. Stage 2 is not yet wired up; first validate host build and inspect output, because the pinned SDK has never been built as a native host tool in this project.

Use built-in recompile-tests command and original fixtures, three leaves: add r3,r3,r4; stw/lwz at r4; addi r3,r3,-5. Relative nm-style symbols: 0,8,20 bytes, actual guest addresses 0x82010000, 0x82010008, 0x82010014. Expected outcomes 0x100000023, big-endian 12 34 56 78 and 0x12345678, 4. Raw instruction words explicitly listed in generate_fixture.py. No proprietary data. Fixture annotations are included for generator's test case output, which is not yet compiled. Structural checks verify all three definitions and declarations, guest load/store macros and absence of unsupported instructions. Generated test case syntax/semantics and PPC behavior not yet validated. Actual host toolchain is clang19, Ubuntu 24.04; dependency selection remains subject to CI. Host generation is independent of cached NVK and does not block previous NROs. 

CI: Horizon synthetic PPC codegen workflow. Watch host dependencies, pinned checkout, native generator build, recompile-tests help, generation marker TT_CODEGEN PASS synthetic-generation, artifact tt-tegra-codegen. If red send run URL. No hardware action until a separate 004B NRO is built. Existing 004A remains accepted.


## Test 004B host CI attempt 1 — XTEST dependency

Run 46712421980, job 142875229589, failed during native SDK CMake configuration at SDL3 cmake/macros.cmake:449: missing XTEST development package. Host installation and pinned dependency retrieval succeeded; no generator compilation or synthetic translation occurred. Failure diagnostics artifact 15525650021. Fix: add libxtst-dev to the host-only apt dependency list in horizon-codegen.yml; preserve SDL3 configuration and all target pins. No Switch source, graphics, runtime, or prior NRO changes. Retry triggered by workflow update; success pending.


## Test 004B host CI attempt 2 — x86-64 SIMD target flags

Run 46717284978, job 142892752476: XTEST now found and CMake configured successfully with Clang 19.1.1. Ninja failed at 529/779 compiling sdk/src/core/memory.cpp; six _mm_shuffle_epi8 always_inline errors because default x86-64 target lacks SSSE3. Artifact 15526141209. Pinned SDK CMakePresets.json includes -march=x86-64-v2 for desktop builds (also v3 variant), while tools/build_host.sh bypasses presets. Fix: explicitly set host-only CFLAGS/CXXFLAGS=-march=x86-64-v2, log/check runner CPU features SSSE3/SSE4.1/SSE4.2 before native generator build. Choose v2 rather than AVX2/v3 to match baseline preset. No source patch, no changes to ARM64 target flags or previous probes. Generator not yet linked, fixture not yet translated. Retry pending.
