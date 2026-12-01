// SPDX-License-Identifier: MIT
// Test 002: native NVK presentation via the pinned ReXGlue window/presenter.
// Synthetic clears only; no guest GPU commands, game data or clock overrides.
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include <rex/logging.h>
#include <rex/system/gpu_plugin.h>
#include <rex/ui/ui_drawer.h>
#include <rex/ui/vulkan/presenter.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
using Clock = std::chrono::steady_clock;
using rex::ui::vulkan::VulkanPresenter;
using rex::ui::vulkan::VulkanUIDrawContext;
class PresentApp;
PresentApp* active_app = nullptr;

class PresentApp final : public rex::ui::WindowedApp, public rex::ui::UIDrawer {
 public:
  explicit PresentApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-present") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<PresentApp>(ctx);
  }

  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-present.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) {
      std::fprintf(stderr, "TT_PRESENT FAIL opening %s\n", path.c_str());
      return false;
    }
    Report("BEGIN", "0.2.0");
    Report("BEGIN", "nvk-provider-presenter");
    graphics_ = rex::system::LoadGpuPlugin("xenos", "vulkan");
    if (!graphics_ || graphics_->SetupPresentation(&app_context()) != 0 ||
        !graphics_->has_presentation() || !graphics_->presenter()) {
      return Fail("nvk-provider-presenter");
    }
    // The explicitly selected xenos/vulkan plugin creates VulkanPresenter.
    presenter_ = static_cast<VulkanPresenter*>(graphics_->presenter());
    Report("PASS", "nvk-provider-presenter");
    Report("BEGIN", "native-window");
    window_ = rex::ui::Window::Create(app_context(), "Table Tennis Tegra Test 002", 1280, 720);
    if (!window_ || !window_->Open() || window_->phase() != rex::ui::Window::Phase::kOpen)
      return Fail("native-window");
    Report("PASS", "native-window");
    Report("BEGIN", "attach-surface");
    window_->SetPresenter(presenter_);
    // Surface ownership is internal to Window; a real swapchain draw callback
    // is the positive evidence of attachment and successful image acquisition.
    Report("INFO", "surface-attachment-requested");
    start_ = Clock::now();
    active_app = this;
    presenter_->AddUIDrawerFromUIThread(this, 0);
    drawer_added_ = true;
    presenter_->RequestUIPaintFromUIThread();
    return true;
  }

  void Draw(rex::ui::UIDrawContext& context) override {
    if (finished_) return;
    auto& vk = static_cast<VulkanUIDrawContext&>(context);
    const uint32_t width = vk.render_target_width();
    const uint32_t height = vk.render_target_height();
    if (width < 3 || height == 0) return;
    const auto now = Clock::now();
    // The completed fence index describes an earlier submission, not the
    // command buffer being recorded right now. Check before recording.
    if (first_submission_ && !phase_completed_ &&
        vk.submission_index_completed() >= first_submission_) {
      phase_completed_ = true;
      completed_at_ = now;
      ReportPhase("PASS", "gpu-submission-completed", vk.submission_index_completed());
    }
    constexpr float colors[3][4] = {
        {1.0f, 0.0f, 0.0f, 1.0f},
        {0.0f, 1.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f, 1.0f},
    };
    const auto& dfn = presenter_->vulkan_device()->functions();
    for (uint32_t band = 0; band < 3; ++band) {
      const uint32_t x0 = width * band / 3;
      const uint32_t x1 = width * (band + 1) / 3;
      VkClearAttachment attachment{};
      attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      attachment.colorAttachment = 0;
      for (uint32_t channel = 0; channel < 4; ++channel)
        attachment.clearValue.color.float32[channel] = colors[(band + phase_) % 3][channel];
      VkClearRect rect{};
      rect.rect.offset = {static_cast<int32_t>(x0), 0};
      rect.rect.extent = {x1 - x0, height};
      rect.baseArrayLayer = 0;
      rect.layerCount = 1;
      dfn.vkCmdClearAttachments(vk.draw_command_buffer(), 1, &attachment, 1, &rect);
    }
    if (frames_++ == 0) Report("PASS", "swapchain-draw-callback");
    if (!first_submission_) {
      first_submission_ = vk.submission_index_current();
      ReportPhase("INFO", "recorded-clear", first_submission_);
      if (log_) {
        std::fprintf(log_, "TT_PRESENT INFO extent=%ux%u format=%d\n", width, height,
                     static_cast<int>(vk.render_pass_format()));
        std::fflush(log_);
      }
    }
  }

  // Called on the SDK's UI thread outside the draw callback; no sleeping,
  // queue waits, cross-thread ownership, or teardown from inside Draw.
  void Tick() {
    if (finished_) return;
    const auto now = Clock::now();
    if (now - start_ >= std::chrono::seconds(20)) {
      Fail("presentation-timeout");
      app_context().RequestDeferredQuit();
      return;
    }
    if (phase_completed_ && now - completed_at_ >= std::chrono::seconds(2)) {
      if (phase_ == 2) {
        success_ = true;
        finished_ = true;
        Report("PASS", "three-color-phases-completed");
        app_context().RequestDeferredQuit();
        return;
      }
      ++phase_;
      first_submission_ = 0;
      phase_completed_ = false;
    }
    presenter_->RequestUIPaintFromUIThread();
  }

 protected:
  void OnDestroy() override {
    active_app = nullptr;
    if (!success_ && !finished_) Fail("interrupted");
    if (window_) {
      Report("BEGIN", "detach-surface");
      window_->SetPresenter(nullptr);
      if (drawer_added_) {
        presenter_->RemoveUIDrawerFromUIThread(this);
        drawer_added_ = false;
      }
      window_->RequestClose();
      window_.reset();
      Report("PASS", "window-shutdown");
    }
    if (graphics_) {
      Report("BEGIN", "graphics-shutdown");
      graphics_->Shutdown();
      graphics_.reset();
      presenter_ = nullptr;
      Report("PASS", "graphics-shutdown");
    }
    if (log_) {
      std::fprintf(log_, "TT_PRESENT INFO recorded_frames=%llu\n",
                   static_cast<unsigned long long>(frames_));
      if (success_) {
        Report("INFO", "visual presentation requires human confirmation");
        Report("PASS", "present-probe-complete");
      }
      std::fclose(log_);
      log_ = nullptr;
    }
  }

 private:
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_PRESENT %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_PRESENT {} {}", state, stage);
  }
  void ReportPhase(const char* state, const char* stage, uint64_t index) {
    if (log_) {
      std::fprintf(log_, "TT_PRESENT %s %s phase=%u submission=%llu\n", state, stage,
                   phase_, static_cast<unsigned long long>(index));
      std::fflush(log_);
    }
    REXLOG_INFO("TT_PRESENT {} {} phase={} submission={}", state, stage, phase_, index);
  }
  bool Fail(const char* stage) {
    finished_ = true;
    success_ = false;
    Report("FAIL", stage);
    return false;
  }
  std::FILE* log_ = nullptr;
  std::unique_ptr<rex::system::IGraphicsSystem> graphics_;
  std::unique_ptr<rex::ui::Window> window_;
  VulkanPresenter* presenter_ = nullptr;
  bool drawer_added_ = false;
  bool finished_ = false;
  bool success_ = false;
  bool phase_completed_ = false;
  uint32_t phase_ = 0;
  uint64_t first_submission_ = 0;
  uint64_t frames_ = 0;
  Clock::time_point start_{};
  Clock::time_point completed_at_{};
};
}  // namespace

extern "C" void RexSwitchUITick(void) {
  if (active_app) active_app->Tick();
}

REX_DEFINE_APP(tt_tegra_present, PresentApp::Create)
