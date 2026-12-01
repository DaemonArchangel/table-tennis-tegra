// SPDX-License-Identifier: MIT
// Test 005C1: original Xenos microcode -> SDK analysis -> SPIR-V -> Vulkan modules.
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include <rex/graphics/format/ucode.h>
#include <rex/graphics/pipeline/shader/spirv_translator.h>
#include <rex/graphics/vulkan/shader.h>
#include <rex/logging.h>
#include <rex/string/buffer.h>
#include <rex/system/gpu_plugin.h>
#include <rex/ui/vulkan/presenter.h>
#include <rex/ui/windowed_app.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
using namespace rex::graphics;
using namespace rex::graphics::ucode;
using Clock = std::chrono::steady_clock;

// One CF pair: ALLOC (position or color), EXEC_END at ALU slot 1.
// One ALU instruction: MAX c0,c0 -> export all four components.
// Use original bit encodings from ucode.h, not game shader bytes.
constexpr std::array<uint32_t, 6> Fixture(bool vertex) {
  const auto alloc = vertex ? AllocType::kVsPosition : AllocType::kPsColors;
  const uint32_t cf_a_hi = (uint32_t(ControlFlowOpcode::kAlloc) << 12) |
                           (uint32_t(alloc) << 9);
  const uint32_t cf_b_lo = 1u | (1u << 12);
  const uint32_t cf_b_hi = uint32_t(ControlFlowOpcode::kExecEnd) << 12;
  const uint32_t dest = vertex ? 62u : 0u;
  const uint32_t alu0 = dest | (1u << 15) | (15u << 16) |
                        (uint32_t(AluScalarOpcode::kRetainPrev) << 26);
  const uint32_t alu2 = uint32_t(AluVectorOpcode::kMax) << 24;
  return {0, cf_a_hi | (cf_b_lo << 16), (cf_b_lo >> 16) | (cf_b_hi << 16),
          alu0, 0, alu2};
}

// Check encoded fixture via the SDK's bitfield decoder before translation.
bool VerifyFixture(const std::array<uint32_t, 6>& words, bool vertex) {
  ControlFlowInstruction cf[2]{};
  UnpackControlFlowInstructions(words.data(), cf);
  AluInstruction alu{};
  std::memcpy(&alu, words.data() + 3, sizeof(alu));
  return cf[0].opcode() == ControlFlowOpcode::kAlloc &&
         cf[0].alloc.alloc_type() == (vertex ? AllocType::kVsPosition : AllocType::kPsColors) &&
         cf[1].opcode() == ControlFlowOpcode::kExecEnd &&
         cf[1].exec.address() == 1 && cf[1].exec.count() == 1 &&
         cf[1].exec.sequence() == 0 && alu.is_export() &&
         alu.vector_dest() == (vertex ? 62u : 0u) &&
         alu.vector_opcode() == AluVectorOpcode::kMax &&
         alu.GetVectorOpResultWriteMask() == 15 &&
         alu.GetScalarOpResultWriteMask() == 0 &&
         !alu.src_is_temp(1) && !alu.src_is_temp(2) &&
         alu.src_reg(1) == 0 && alu.src_reg(2) == 0 &&
         alu.src_swizzle(1) == 0 && alu.src_swizzle(2) == 0;
}

// Structural check only. Full SPIR-V validation is done off-device on dumps.
bool CheckSpirv(const std::vector<uint8_t>& binary, bool vertex) {
  if (binary.size() < 20 || binary.size() % 4) return false;
  auto word = [&](size_t i) {
    uint32_t value;
    std::memcpy(&value, binary.data() + i * 4, 4);
    return value;
  };
  if (word(0) != 0x07230203 || word(3) == 0 || word(4) != 0) return false;
  bool entry = false;
  const size_t count = binary.size() / 4;
  for (size_t i = 5; i < count;) {
    const auto inst = word(i);
    const uint32_t n = inst >> 16;
    if (!n || n > count - i) return false;
    // OpEntryPoint = 15; execution model Vertex = 0, Fragment = 4.
    if ((inst & 0xFFFF) == 15 && n >= 4 && word(i + 1) == (vertex ? 0u : 4u))
      entry = true;
    i += n;
  }
  return entry;
}

class UcodeApp final : public rex::ui::WindowedApp {
 public:
  explicit UcodeApp(rex::ui::WindowedAppContext& ctx) : WindowedApp(ctx, "tt-tegra-ucode") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<UcodeApp>(ctx);
  }
  bool OnInitialize() override {
    dir_ = RexSwitchLogDir();
    log_ = std::fopen((dir_ + "tt-ucode.log").c_str(), "w");
    if (!log_) return false;
    Report("BEGIN", "0.5.2");
    Report("INFO", "original Xenos microcode, translation and shader module creation only");
    graphics_ = rex::system::LoadGpuPlugin("xenos", "vulkan");
    if (!graphics_ || graphics_->SetupPresentation(&app_context()) != 0 ||
        !graphics_->presenter()) return Fail("nvk-provider");
    Report("PASS", "nvk-provider");
    auto* presenter = static_cast<rex::ui::vulkan::VulkanPresenter*>(graphics_->presenter());
    const auto* device = presenter->vulkan_device();
    if (!device) return Fail("vulkan-device");
    if (!Run(device, true) || !Run(device, false)) return false;
    success_ = true;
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
    if (log_) {
      if (success_) Report("PASS", "ucode-probe-complete");
      std::fclose(log_);
      log_ = nullptr;
    }
  }
 private:
  bool Run(const rex::ui::vulkan::VulkanDevice* device, bool vertex) {
    const char* stage = vertex ? "vertex" : "pixel";
    const auto words = Fixture(vertex);
    Report("BEGIN", stage);
    if (!VerifyFixture(words, vertex)) return Fail("fixture-decode");
    Report("PASS", "fixture-decode");
    vulkan::VulkanShader shader(device,
        vertex ? xenos::ShaderType::kVertex : xenos::ShaderType::kPixel,
        vertex ? 0x545456530001ULL : 0x545450530001ULL,
        words.data(), words.size(), std::endian::native);
    rex::string::StringBuffer disasm;
    shader.AnalyzeUcode(disasm);
    std::fprintf(log_, "TT_UCODE INFO %s disassembly:\n%s\n", stage,
                 shader.ucode_disassembly().c_str());
    std::fflush(log_);
    if (!shader.is_ucode_analyzed() || shader.ucode_disassembly().empty() ||
        (!vertex && !shader.writes_color_target(0))) return Fail("ucode-analysis");
    Report("PASS", "ucode-analysis");
    // Use the real device feature profile. No MSAA, fragment interlock or scaling.
    SpirvShaderTranslator translator(SpirvShaderTranslator::Features(device),
                                     false, false, false, 1, 1);
    const uint64_t modification = vertex ?
        translator.GetDefaultVertexShaderModification(0) :
        translator.GetDefaultPixelShaderModification(0);
    auto* translation = static_cast<vulkan::VulkanShader::VulkanTranslation*>(
        shader.GetOrCreateTranslation(modification));
    if (!translation) return Fail("translation-allocation");
    Report("BEGIN", "translate-spirv");
    const auto begin = Clock::now();
    const bool translated = translator.TranslateAnalyzedShader(*translation);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - begin);
    for (const auto& err : translation->errors()) {
      std::fprintf(log_, "TT_UCODE INFO %s fatal=%d %s\n", stage, int(err.is_fatal),
                   err.message.c_str());
    }
    const auto& binary = translation->translated_binary();
    std::fprintf(log_, "TT_UCODE INFO %s translation_ms=%lld spirv_bytes=%zu\n",
                 stage, static_cast<long long>(ms.count()), binary.size());
    std::fflush(log_);
    if (!translated || !translation->is_valid() || !translation->is_translated() ||
        !CheckSpirv(binary, vertex)) return Fail("translate-spirv");
    Report("PASS", "translate-spirv");
    const auto path = dir_ + (vertex ? "tt-vertex.spv" : "tt-pixel.spv");
    auto* out = std::fopen(path.c_str(), "wb");
    if (!out) return Fail("spirv-dump-open");
    const auto written = std::fwrite(binary.data(), 1, binary.size(), out);
    const int closed = std::fclose(out);
    if (written != binary.size() || closed != 0) return Fail("spirv-dump-write");
    Report("PASS", "spirv-dump");
    if (translation->GetOrCreateShaderModule() == VK_NULL_HANDLE ||
        !translation->is_valid()) return Fail("shader-module");
    Report("PASS", vertex ? "vertex-shader-module" : "pixel-shader-module");
    // VulkanShader owns its translations/modules and destroys them on scope exit.
    return true;
  }
  bool Fail(const char* stage) { success_ = false; Report("FAIL", stage); return false; }
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_UCODE %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_UCODE {} {}", state, stage);
  }
  std::unique_ptr<rex::system::IGraphicsSystem> graphics_;
  std::string dir_;
  std::FILE* log_ = nullptr;
  bool success_ = false;
};
}  // namespace
REX_DEFINE_APP(tt_tegra_ucode, UcodeApp::Create)
