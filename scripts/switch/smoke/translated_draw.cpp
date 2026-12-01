// SPDX-License-Identifier: MIT
// Test 005C2a: translated Xenos vertex fetch and pixel export in a native Vulkan pipeline.
// Based on this project's validated Test 005C2a presentation harness; no PM4 draw yet.
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include <bit>
#include <cstring>
#include <vector>
#include <rex/graphics/format/ucode.h>
#include <rex/graphics/pipeline/shader/spirv_translator.h>
#include <rex/graphics/vulkan/shader.h>
#include <rex/string/buffer.h>

#include <rex/logging.h>
#include <rex/system/gpu_plugin.h>
#include <rex/ui/ui_drawer.h>
#include <rex/ui/vulkan/presenter.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
using Clock = std::chrono::steady_clock;
using namespace rex::graphics;
using namespace rex::graphics::ucode;
using Device = rex::ui::vulkan::VulkanDevice;
using Translator = SpirvShaderTranslator;
// ALLOC position; EXEC_END (vfetch r1, r0.x, vf0; max oPos, r1,r1).
// ALLOC colors; EXEC_END (max oC0,c0,c0), same pixel fixture as 005C1.
constexpr uint32_t kVertex[] = {
    0, 0x2001C200, 0x20000009,
    (1u << 12) | (1u << 19), 0x688u | (1u << 13) |
        (uint32_t(xenos::VertexFormat::k_32_32_32_32_FLOAT) << 16), 4,
    62u | (1u << 15) | (15u << 16) | (uint32_t(AluScalarOpcode::kRetainPrev) << 26),
    0, (1u << 8) | (1u << 16) | (uint32_t(AluVectorOpcode::kMax) << 24) |
        (1u << 30) | (1u << 31)};
constexpr uint32_t kPixel[] = {
    0, 0x1001C400, 0x20000000,
    (1u << 15) | (15u << 16) | (uint32_t(AluScalarOpcode::kRetainPrev) << 26),
    0, uint32_t(AluVectorOpcode::kMax) << 24};
struct Buffer {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
};
using rex::ui::vulkan::VulkanPresenter;
using rex::ui::vulkan::VulkanUIDrawContext;
class TranslatedDrawApp;
TranslatedDrawApp* active_app = nullptr;

class TranslatedDrawApp final : public rex::ui::WindowedApp, public rex::ui::UIDrawer {
 public:
  explicit TranslatedDrawApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-translated-draw") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<TranslatedDrawApp>(ctx);
  }

  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-translated-draw.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) {
      std::fprintf(stderr, "TT_XDRAW FAIL opening %s\n", path.c_str());
      return false;
    }
    Report("BEGIN", "0.5.3");
    Report("INFO", "translated Xenos shaders and native Vulkan draw; no PM4 draw");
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
    window_ = rex::ui::Window::Create(app_context(), "Table Tennis Tegra Test 005C2a", 1280, 720);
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
    dfn.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 2, sets_, 0, nullptr);
    dfn.vkCmdDraw(cmd, 3, 1, 0, 0);
    if (frames_++ == 0) Report("PASS", "swapchain-draw-callback");
    if (!first_submission_) {
      first_submission_ = vk.submission_index_current();
      ReportPhase("INFO", "recorded-triangle", first_submission_);
      if (log_) {
        std::fprintf(log_, "TT_XDRAW INFO extent=%ux%u format=%d\n", width, height,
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
    if (phase_completed_ && now - completed_at_ >= std::chrono::seconds(4)) {
      success_ = true;
      finished_ = true;
      Report("PASS", "translated-draw-completed");
      app_context().RequestDeferredQuit();
      return;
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
      if (pool_) dfn.vkDestroyDescriptorPool(dev->device(), pool_, nullptr);
      for (auto l : set_layouts_) if (l) dfn.vkDestroyDescriptorSetLayout(dev->device(), l, nullptr);
      for (const auto& b : buffers_) {
        if (b.buffer) dfn.vkDestroyBuffer(dev->device(), b.buffer, nullptr);
        if (b.memory) dfn.vkFreeMemory(dev->device(), b.memory, nullptr);
      }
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
      std::fprintf(log_, "TT_XDRAW INFO recorded_frames=%llu\n",
                   static_cast<unsigned long long>(frames_));
      if (success_) {
        Report("INFO", "visual presentation requires human confirmation");
        Report("PASS", "translated-draw-probe-complete");
      }
      std::fclose(log_);
      log_ = nullptr;
    }
  }

 private:
  bool VkCheck(VkResult result, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_XDRAW INFO %s VkResult=%d\n", stage, int(result));
      std::fflush(log_);
    }
    return result == VK_SUCCESS || Fail(stage);
  }
  bool MakeTranslatedModule(const Device* dev, bool vertex, VkShaderModule& out) {
    const uint32_t* words = vertex ? kVertex : kPixel;
    const size_t count = vertex ? std::size(kVertex) : std::size(kPixel);
    ControlFlowInstruction cf[2]{};
    UnpackControlFlowInstructions(words, cf);
    if (cf[0].opcode() != ControlFlowOpcode::kAlloc ||
        cf[1].opcode() != ControlFlowOpcode::kExecEnd ||
        cf[1].exec.address() != 1 || cf[1].exec.count() != (vertex ? 2u : 1u))
      return Fail("fixture-cf");
    if (vertex) {
      VertexFetchInstruction fetch{};
      std::memcpy(&fetch, words + 3, sizeof(fetch));
      if (fetch.opcode() != FetchOpcode::kVertexFetch || fetch.src() != 0 ||
          fetch.dest() != 1 || fetch.fetch_constant_index() != 0 ||
          fetch.dest_swizzle() != 0x688 || fetch.stride() != 4 ||
          fetch.data_format() != xenos::VertexFormat::k_32_32_32_32_FLOAT)
        return Fail("fixture-vfetch");
    }
    vulkan::VulkanShader shader(dev, vertex ? xenos::ShaderType::kVertex : xenos::ShaderType::kPixel,
        vertex ? 0x545456530002ULL : 0x545450530001ULL, words, count, std::endian::native);
    rex::string::StringBuffer disasm;
    shader.AnalyzeUcode(disasm);
    std::fprintf(log_, "TT_XDRAW INFO %s disassembly:\n%s\n", vertex ? "vertex" : "pixel",
                 shader.ucode_disassembly().c_str());
    std::fflush(log_);
    if (!shader.is_ucode_analyzed() ||
        (vertex ? shader.vertex_bindings().empty() : !shader.writes_color_target(0)))
      return Fail("ucode-analysis");
    Translator translator(Translator::Features(dev), false, false, false, 1, 1);
    // The physical device in 005C1 produced one shared memory binding.
    // Refuse a different profile rather than guessing array layout.
    if (translator.GetSharedMemoryStorageBufferCountLog2() != 0)
      return Fail("shared-memory-binding-count");
    auto* translation = shader.GetOrCreateTranslation(vertex ?
        translator.GetDefaultVertexShaderModification(0) :
        translator.GetDefaultPixelShaderModification(0));
    if (!translation || !translator.TranslateAnalyzedShader(*translation) ||
        !translation->is_valid()) return Fail("translate");
    const auto& bytes = translation->translated_binary();
    if (bytes.size() < 20 || bytes.size() % 4) return Fail("spirv-size");
    std::vector<uint32_t> code(bytes.size() / 4);
    std::memcpy(code.data(), bytes.data(), bytes.size());
    if (code[0] != 0x07230203) return Fail("spirv-magic");
    VkShaderModuleCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = bytes.size();
    ci.pCode = code.data();
    return VkCheck(dev->functions().vkCreateShaderModule(dev->device(), &ci, nullptr, &out),
                   vertex ? "translated-vertex-module" : "translated-pixel-module");
  }

  bool FillBuffer(const Device* dev, Buffer& b, VkBufferUsageFlags usage,
                  const void* data, size_t bytes) {
    constexpr VkDeviceSize size = 4096;
    if (bytes > size) return Fail("buffer-size");
    const auto& f = dev->functions();
    VkBufferCreateInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = size;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!VkCheck(f.vkCreateBuffer(dev->device(), &bi, nullptr, &b.buffer), "create-buffer"))
      return false;
    VkMemoryRequirements req{};
    f.vkGetBufferMemoryRequirements(dev->device(), b.buffer, &req);
    const uint32_t types = req.memoryTypeBits & dev->memory_types().host_visible &
                           dev->memory_types().host_coherent;
    if (!types) return Fail("host-coherent-memory");
    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = std::countr_zero(types);
    if (!VkCheck(f.vkAllocateMemory(dev->device(), &ai, nullptr, &b.memory), "allocate-buffer") ||
        !VkCheck(f.vkBindBufferMemory(dev->device(), b.buffer, b.memory, 0), "bind-buffer"))
      return false;
    void* mapped = nullptr;
    if (!VkCheck(f.vkMapMemory(dev->device(), b.memory, 0, size, 0, &mapped), "map-buffer"))
      return false;
    std::memset(mapped, 0, size);
    if (bytes) std::memcpy(mapped, data, bytes);
    f.vkUnmapMemory(dev->device(), b.memory);
    return true;
  }

  bool CreateDescriptors(const Device* dev) {
    const auto& f = dev->functions();
    const auto device = dev->device();
    // Vertex payload in a small shared-memory buffer, address zero.
    // All three vfetch accesses are inside the 12-dword range.
    const float positions[] = {0,-0.75f,0.5f,1, -0.72f,0.65f,0.5f,1, 0.72f,0.65f,0.5f,1};
    Translator::SystemConstants sys{};
    sys.flags = Translator::kSysFlag_WNotReciprocal | Translator::kSysFlag_PrimitivePolygonal |
                Translator::kSysFlag_AlphaPassIfLess | Translator::kSysFlag_AlphaPassIfEqual |
                Translator::kSysFlag_AlphaPassIfGreater;
    sys.line_loop_closing_index = UINT32_MAX;
    sys.vertex_index_max = 2;
    for (auto& v : sys.ndc_scale) v = 1.0f;
    for (auto& v : sys.color_exp_bias) v = 1.0f;
    const float cyan[] = {0,1,1,1};
    const uint32_t fetch[] = {uint32_t(xenos::FetchConstantType::kVertex),
                             (12u << 2) | uint32_t(xenos::Endian::kNone)};
    if (!FillBuffer(dev, buffers_[0], VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, positions, sizeof(positions)) ||
        !FillBuffer(dev, buffers_[1], VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &sys, sizeof(sys)) ||
        !FillBuffer(dev, buffers_[2], VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, nullptr, 0) ||
        !FillBuffer(dev, buffers_[3], VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, cyan, sizeof(cyan)) ||
        !FillBuffer(dev, buffers_[4], VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, nullptr, 0) ||
        !FillBuffer(dev, buffers_[5], VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, fetch, sizeof(fetch)))
      return false;
    const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutBinding storage{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,stages,nullptr};
    VkDescriptorSetLayoutBinding constants[5]{};
    for (uint32_t i = 0; i < 5; ++i)
      constants[i] = {i,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,stages,nullptr};
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = 1;
    li.pBindings = &storage;
    if (!VkCheck(f.vkCreateDescriptorSetLayout(device, &li, nullptr, &set_layouts_[0]),
                 "storage-layout")) return false;
    li.bindingCount = 5;
    li.pBindings = constants;
    if (!VkCheck(f.vkCreateDescriptorSetLayout(device, &li, nullptr, &set_layouts_[1]),
                 "constants-layout")) return false;
    VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},
                                    {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,5}};
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 2;
    pi.poolSizeCount = 2;
    pi.pPoolSizes = sizes;
    if (!VkCheck(f.vkCreateDescriptorPool(device, &pi, nullptr, &pool_), "descriptor-pool"))
      return false;
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = pool_;
    ai.descriptorSetCount = 2;
    ai.pSetLayouts = set_layouts_;
    if (!VkCheck(f.vkAllocateDescriptorSets(device, &ai, sets_), "descriptor-sets")) return false;
    VkDescriptorBufferInfo infos[6]{};
    VkWriteDescriptorSet writes[6]{};
    for (uint32_t i = 0; i < 6; ++i) {
      infos[i] = {buffers_[i].buffer, 0, 4096};
      writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[i].dstSet = sets_[i ? 1 : 0];
      writes[i].dstBinding = i ? i - 1 : 0;
      writes[i].descriptorCount = 1;
      writes[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      writes[i].pBufferInfo = &infos[i];
    }
    f.vkUpdateDescriptorSets(device, 6, writes, 0, nullptr);
    Report("PASS", "translated-descriptors");
    return true;
  }

  bool CreatePipeline(const VulkanUIDrawContext& vk) {
    const auto* dev = presenter_->vulkan_device();
    const auto& dfn = dev->functions();
    const auto device = dev->device();
    VkShaderModule modules[2]{};
    Report("BEGIN", "translated-shader-modules");
    bool ok = MakeTranslatedModule(dev, true, modules[0]);
    if (ok) ok = MakeTranslatedModule(dev, false, modules[1]);
    if (ok) {
      Report("PASS", "translated-shader-modules");
      ok = CreateDescriptors(dev);
    }
    if (ok) {
      VkPipelineLayoutCreateInfo li{};
      li.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
      li.setLayoutCount = 2;
      li.pSetLayouts = set_layouts_;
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
        std::fprintf(log_, "TT_XDRAW INFO pipeline_create_ms=%lld\n",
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
      std::fprintf(log_, "TT_XDRAW %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_XDRAW {} {}", state, stage);
  }
  void ReportPhase(const char* state, const char* stage, uint64_t index) {
    if (log_) {
      std::fprintf(log_, "TT_XDRAW %s %s phase=%u submission=%llu\n", state, stage,
                   phase_, static_cast<unsigned long long>(index));
      std::fflush(log_);
    }
    REXLOG_INFO("TT_XDRAW {} {} phase={} submission={}", state, stage, phase_, index);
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
  Buffer buffers_[6]{};
  VkDescriptorSetLayout set_layouts_[2]{};
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkDescriptorSet sets_[2]{};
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

REX_DEFINE_APP(tt_tegra_translated_draw, TranslatedDrawApp::Create)
