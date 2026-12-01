# Test 002 — Native presentation probe

Status: implementation committed, CI/hardware pending. Test 001 stays unchanged.

Build: horizon-smoke workflow builds both independent executables against the same pinned SDK and architecture-validated Mesa archive. Test 002 artifact name `tt-tegra-present`; unstripped ELF and SHA256 list included. Latest source-fix run: 46701076786. Do not deploy an incomplete build.

## Procedure

1. Download successful Test 002 artifact; extract tt-tegra-present.nro to sdmc:/switch/tt-tegra-present/tt-tegra-present.nro.
2. Launch in full application/title override, stock clocks, preferably handheld. Do not change dock/focus during first run.
3. Expect full-screen vertical RGB bands, then GBR, then BRG; each phase remains active for at least two seconds after a completed GPU submission is observed. The probe requests automatic exit after three phases. A 20-second UI-loop timeout marks failure if no progress; this is not a GPU hang watchdog.
4. Send tt-present.log, rex_stderr.log, other rex/crash logs if present, and describe observed colors, transitions, and return to hbmenu. Default log directory sdmc:/switch/tt-tegra-present/logs/rex/ (fallback may be elsewhere per SDK).
5. If frozen, use normal system exit if possible and save logs. Do not keep relaunching a reproducible crash.

## Implementation

scripts/switch/smoke/present.cpp uses static xenos/vulkan provider, Window::Create/Open, Window::SetPresenter, UIDrawer in the SDK's active swapchain render pass, vkCmdClearAttachments with 3 non-overlapping rectangles. The pinned SDK's RexSwitchUITick drives timed phase changes and requests paints on the UI thread. Draw tracks first submission and later completed index for each phase; teardown is deferred outside Draw, surface detached before graphics shutdown. Test is game-free, does not initialize guest memory and does not change clocks. No SDK runtime patches added.

Expected markers: PASS nvk-provider-presenter, PASS native-window, INFO surface-attachment-requested, PASS swapchain-draw-callback, INFO recorded-clear phase=N submission=..., PASS gpu-submission-completed phase=N submission=... for phases 0,1,2, PASS three-color-phases-completed, PASS window-shutdown, PASS graphics-shutdown, PASS present-probe-complete. Final marker is contingent on all phases and teardown. Visual presentation requires human confirmation; fence counters alone do not prove display output or per-frame present success. No shader pipeline/guest GPU draw, HID, audio, or performance validation. Follow with synthetic shader pipeline and guest execution probes.

Source: pinned Mass Effect NX SDK 650e14ef... ui/window.h, ui/ui_drawer.h, ui/vulkan/presenter.h, ui/vulkan/device.h, src/ui/vulkan/vulkan_presenter.cpp, src/ui/windowed_app_context_switch.cpp. Use existing public APIs (HasSurface is protected and not called). Changes 9ba2991, c61e7ec, df21102, 7aac754, bdc85c7, d18c54d. Earlier CI snapshot 7aac754 contains a protected HasSurface call and may fail; corrected build is d18c54d. No project rename.
