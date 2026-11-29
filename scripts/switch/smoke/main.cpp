// SPDX-License-Identifier: MIT
// Game-independent Horizon runtime probe. Uses the pinned ReXGlue SDK public API.
// No retail data, guest code, networking or clock overrides.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

#include <rex/logging.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/xmemory.h>
#include <rex/ui/windowed_app.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
class SmokeApp final : public rex::ui::WindowedApp {
 public:
  explicit SmokeApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-smoke") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<SmokeApp>(ctx);
  }

  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-smoke.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) {
      std::fprintf(stderr, "TT_SMOKE FAIL opening %s\n", path.c_str());
      return false;
    }
    Report("BEGIN", "0.1.0");
    Report("BEGIN", "thread-clock");
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    bool worker_ran = false;
    std::thread worker([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      worker_ran = true;
    });
    worker.join();  // join establishes synchronization for worker_ran.
    if (!worker_ran || Clock::now() <= start) return Fail("thread-clock");
    Report("PASS", "thread-clock");

    Report("BEGIN", "guest-memory");
    memory_ = std::make_unique<rex::memory::Memory>();
    if (!memory_->Initialize()) return Fail("guest-memory-init");
    constexpr uint32_t size = 4096;
    const auto addr = memory_->SystemHeapAlloc(size, size);
    if (!addr) return Fail("virtual-alloc");
    auto* bytes = memory_->TranslateVirtual<uint8_t*>(addr);
    for (uint32_t i = 0; i < size; ++i) bytes[i] = static_cast<uint8_t>(i ^ 0xA5);
    for (uint32_t i = 0; i < size; ++i) {
      if (bytes[i] != static_cast<uint8_t>(i ^ 0xA5)) return Fail("virtual-readback");
    }
    memory_->SystemHeapFree(addr);
    Report("PASS", "virtual-alloc-readback-free");

    const auto alias = memory_->SystemHeapAlloc(size, size, rex::memory::kSystemHeapPhysical);
    if (!alias) return Fail("physical-alloc");
    const auto physical = memory_->GetPhysicalAddress(alias);
    if (physical == UINT32_MAX) return Fail("physical-translate");
    auto* guest = memory_->TranslateVirtual<uint8_t*>(alias);
    auto* backing = memory_->TranslatePhysical<uint8_t*>(physical);
    guest[0] = 0x5A;
    if (backing[0] != 0x5A) return Fail("physical-alias-read");
    backing[1] = 0xC3;
    if (guest[1] != 0xC3) return Fail("physical-alias-write");
    memory_->SystemHeapFree(alias);
    Report("PASS", "physical-alias-readback-free");

    Report("BEGIN", "static-xenos-nvk");
    graphics_ = rex::system::LoadGpuPlugin("xenos", "vulkan");
    if (!graphics_) return Fail("static-xenos-load");
    if (graphics_->SetupPresentation(&app_context()) != 0 ||
        !graphics_->has_presentation() || !graphics_->presenter()) {
      return Fail("nvk-presentation-init");
    }
    Report("PASS", "nvk-provider-presenter-init");
    Report("INFO", "no surface, draw, audio, HID or guest GPU test performed");
    app_context().RequestDeferredQuit();
    return true;
  }

 protected:
  void OnDestroy() override {
    if (graphics_) {
      Report("BEGIN", "graphics-shutdown");
      graphics_->Shutdown();
      graphics_.reset();
      Report("PASS", "graphics-shutdown");
    }
    if (memory_) {
      Report("BEGIN", "memory-shutdown");
      memory_.reset();
      Report("PASS", "memory-shutdown");
    }
    if (log_) {
      if (success_) Report("PASS", "smoke-complete");
      std::fclose(log_);
      log_ = nullptr;
    }
  }

 private:
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_SMOKE %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_SMOKE {} {}", state, stage);
  }
  bool Fail(const char* stage) {
    success_ = false;
    Report("FAIL", stage);
    return false;
  }

  bool success_ = true;
  std::FILE* log_ = nullptr;
  std::unique_ptr<rex::memory::Memory> memory_;
  std::unique_ptr<rex::system::IGraphicsSystem> graphics_;
};
}  // namespace

REX_DEFINE_APP(tt_tegra_smoke, SmokeApp::Create)
