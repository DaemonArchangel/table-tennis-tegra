// SPDX-License-Identifier: MIT
// Test 003: real Vulkan shader pipeline in the validated presenter.
// Synthetic SPIR-V draw only; no guest GPU commands, game data or clock overrides.
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include "probe_vert.h"
#include "probe_frag.h"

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
class ShaderApp;
ShaderApp* active_app = nullptr;

class ShaderApp final : public rex::ui::WindowedApp, public rex::ui::UIDrawer {
 public:
  explicit ShaderApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-shader") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<ShaderApp>(ctx);
  }

  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-shader.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) {
      std::fprintf(stderr, "TT_SHADER FAIL opening %s\n", path.c_str());
      return false;
    }
    Report("BEGIN", "0.3.0");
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
    window_ = rex::ui::Window::Create(app_context(), "Table Tennis Tegra Test 003", 1280, 720);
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
    if (!pipeline_ && !CreatePipeline(vk)) {
      app_context().RequestDeferredQuit();
      return;
    }
    if (vk.render_pass_format() != pipeline_format_) {
      Fail("swapchain-format-changed");
      app_context().RequestDeferredQuit();
      return;
    }
    const auto& dfn = presenter_->vulkan_device()->functions();
    VkClearAttachment clear{};
    clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    clear.colorAttachment = 0;
    clear.clearValue.color.float32[3] = 1.0f;
    VkClearRect rect{};
    rect.rect.extent = {width, height};
    rect.layerCount = 1;
    dfn.vkCmdClearAttachments(vk.draw_command_buffer(), 1, &clear, 1, &rect);
    VkViewport viewport{0.0f, 0.0f, float(width), float(height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {width, height}};
    const auto cmd = vk.draw_command_buffer();
    dfn.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    dfn.vkCmdSetViewport(cmd, 0, 1, &viewport);
    dfn.vkCmdSetScissor(cmd, 0, 1, &scissor);
    dfn.vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(phase_), &phase_);
    dfn.vkCmdDraw(cmd, 3, 1, 0, 0);
    if (frames_++ == 0) Report("PASS", "swapchain-draw-callback");
    if (!first_submission_) {
      first_submission_ = vk.submission_index_current();
      ReportPhase("INFO", "recorded-triangle", first_submission_);
      if (log_) {
        std::fprintf(log_, "TT_SHADER INFO extent=%ux%u format=%d\n", width, height,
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
        Report("PASS", "three-shader-phases-completed");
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
    // Detaching the surface above retires the swapchain and waits for paint
    // submissions in the pinned SDK. Destroy pipeline resources while device lives.
    if (presenter_) {
      const auto* dev = presenter_->vulkan_device();
      const auto& dfn = dev->functions();
      if (pipeline_) dfn.vkDestroyPipeline(dev->device(), pipeline_, nullptr);
      if (layout_) dfn.vkDestroyPipelineLayout(dev->device(), layout_, nullptr);
      pipeline_ = VK_NULL_HANDLE;
      layout_ = VK_NULL_HANDLE;
      Report("PASS", "pipeline-resources-destroyed");
    }
    if (graphics_) {
      Report("BEGIN", "graphics-shutdown");
      graphics_->Shutdown();
      graphics_.reset();
      presenter_ = nullptr;
      Report("PASS", "graphics-shutdown");
    }
    if (log_) {
      std::fprintf(log_, "TT_SHADER INFO recorded_frames=%llu\n",
                   static_cast<unsigned long long>(frames_));
      if (success_) {
        Report("INFO", "visual presentation requires human confirmation");
        Report("PASS", "shader-probe-complete");
      }
      std::fclose(log_);
      log_ = nullptr;
    }
  }

 private:
  bool VkCheck(VkResult result, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_SHADER INFO %s VkResult=%d\n", stage, int(result));
      std::fflush(log_);
    }
    return result == VK_SUCCESS || Fail(stage);
  }
  bool CreatePipeline(const VulkanUIDrawContext& vk) {
    const auto* dev = presenter_->vulkan_device();
    const auto& dfn = dev->functions();
    const auto device = dev->device();
    VkShaderModule modules[2]{};
    auto make_module = [&](const uint32_t* words, size_t bytes, VkShaderModule& out) {
      VkShaderModuleCreateInfo info{};
      info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
      info.codeSize = bytes;
      info.pCode = words;
      return dfn.vkCreateShaderModule(device, &info, nullptr, &out);
    };
    Report("BEGIN", "shader-modules");
    bool ok = VkCheck(make_module(probe_vert, sizeof(probe_vert), modules[0]), "vertex-module");
    if (ok) ok = VkCheck(make_module(probe_frag, sizeof(probe_frag), modules[1]), "fragment-module");
    if (ok) {
      Report("PASS", "shader-modules");
      VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(uint32_t)};
      VkPipelineLayoutCreateInfo li{};
      li.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
      li.pushConstantRangeCount = 1;
      li.pPushConstantRanges = &push;
      ok = VkCheck(dfn.vkCreatePipelineLayout(device, &li, nullptr, &layout_), "pipeline-layout");
    }
    if (ok) {
      VkPipelineShaderStageCreateInfo stages[2]{};
      for (uint32_t i = 0; i < 2; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[i].module = modules[i];
        stages[i].pName = "main";
      }
      VkPipelineVertexInputStateCreateInfo vi{};
      vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
      VkPipelineInputAssemblyStateCreateInfo ia{};
      ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
      ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
      VkPipelineViewportStateCreateInfo vs{};
      vs.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
      vs.viewportCount = vs.scissorCount = 1;
      VkPipelineRasterizationStateCreateInfo rs{};
      rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
      rs.polygonMode = VK_POLYGON_MODE_FILL;
      rs.cullMode = VK_CULL_MODE_NONE;
      rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
      rs.lineWidth = 1.0f;
      VkPipelineMultisampleStateCreateInfo ms{};
      ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
      ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
      VkPipelineColorBlendAttachmentState ca{};
      ca.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
      VkPipelineColorBlendStateCreateInfo cb{};
      cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
      cb.attachmentCount = 1;
      cb.pAttachments = &ca;
      const VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
      VkPipelineDynamicStateCreateInfo ds{};
      ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
      ds.dynamicStateCount = 2;
      ds.pDynamicStates = dynamic;
      VkGraphicsPipelineCreateInfo pi{};
      pi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
      pi.stageCount = 2;
      pi.pStages = stages;
      pi.pVertexInputState = &vi;
      pi.pInputAssemblyState = &ia;
      pi.pViewportState = &vs;
      pi.pRasterizationState = &rs;
      pi.pMultisampleState = &ms;
      pi.pColorBlendState = &cb;
      pi.pDynamicState = &ds;
      pi.layout = layout_;
      pi.renderPass = vk.render_pass();
      pi.subpass = 0;
      pi.basePipelineIndex = -1;
      Report("BEGIN", "graphics-pipeline");
      const auto start = Clock::now();
      ok = VkCheck(dfn.vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr,
                                                 &pipeline_), "graphics-pipeline");
      if (log_) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
        std::fprintf(log_, "TT_SHADER INFO pipeline_create_ms=%lld\n",
                     static_cast<long long>(ms.count()));
        std::fflush(log_);
      }
      if (ok) {
        pipeline_format_ = vk.render_pass_format();
        Report("PASS", "graphics-pipeline");
      }
    }
    for (auto module : modules) {
      if (module) dfn.vkDestroyShaderModule(device, module, nullptr);
    }
    return ok;
  }
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_SHADER %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_SHADER {} {}", state, stage);
  }
  void ReportPhase(const char* state, const char* stage, uint64_t index) {
    if (log_) {
      std::fprintf(log_, "TT_SHADER %s %s phase=%u submission=%llu\n", state, stage,
                   phase_, static_cast<unsigned long long>(index));
      std::fflush(log_);
    }
    REXLOG_INFO("TT_SHADER {} {} phase={} submission={}", state, stage, phase_, index);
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
  VkPipeline pipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout layout_ = VK_NULL_HANDLE;
  VkFormat pipeline_format_ = VK_FORMAT_UNDEFINED;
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

REX_DEFINE_APP(tt_tegra_shader, ShaderApp::Create)
