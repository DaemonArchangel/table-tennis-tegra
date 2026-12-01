// SPDX-License-Identifier: MIT
// Test 005D: actual guest PM4 draws, resolves and framebuffer swaps.
// No native Vulkan draw, no retail data, no clock overrides.
#include <array>
#include <bit>
#include <vector>
#include <rex/cvar.h>
#include <rex/graphics/format/ucode.h>
#include <rex/graphics/registers.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <string>
#include <thread>

#include <rex/graphics/command_processor.h>
#include <rex/graphics/graphics_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/mmio_handler.h>
#include <rex/system/xmemory.h>
#include <rex/ui/windowed_app.h>
#include <rex/ui/window.h>
#include <rex/ui/presenter.h>

extern "C" const char* RexSwitchLogDir(void);
REXCVAR_DECLARE(std::string, readback_resolve);
REXCVAR_DECLARE(bool, async_shader_compilation);

namespace {
using namespace rex::graphics;
using namespace rex::graphics::xenos;
using namespace rex::graphics::ucode;
constexpr uint32_t kPage = 0x10000;
constexpr uint32_t kRingWords = 512;
constexpr uint32_t kReadback = 0x1000;
constexpr uint32_t kProgress = 0x1004;
constexpr uint32_t kVertices = 0x2000;
constexpr uint32_t kRect = 0x2100;
constexpr uint32_t kOutput = 0x4000;
constexpr uint32_t kOutput2 = 0x9000;
constexpr uint32_t kWidth = 64, kHeight = 64;
constexpr uint32_t kImageBytes = kWidth * kHeight * 4;
static_assert(kOutput + kImageBytes < kOutput2 && kOutput2 + kImageBytes < kPage);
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


constexpr uint32_t kMMIO = 0x7FC80000;
constexpr uint32_t kWritePointer = kMMIO + 0x01C5 * 4;

class GuestSwapApp final : public rex::ui::WindowedApp {
 public:
  explicit GuestSwapApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-guest-swap") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<GuestSwapApp>(ctx);
  }

  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-guest-swap.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) return false;
    Report("BEGIN", "0.5.5");
    Report("INFO", "guest PM4 draw/resolve/swap, no CPU resolve readback");
    REXCVAR_SET(readback_resolve, "none");
    REXCVAR_SET(async_shader_compilation, false);
    Report("BEGIN", "runtime-setup");
    rex::RuntimeConfig config{};
    config.graphics = rex::system::LoadGpuPlugin("xenos", "vulkan");
    if (!config.graphics) return Fail("load-xenos-vulkan");
    // No title or game data is mounted.
    runtime_ = std::make_unique<rex::Runtime>(std::filesystem::path{});
    runtime_->set_app_context(&app_context());
    const auto status = runtime_->Setup(std::move(config));
    std::fprintf(log_, "TT_GSWAP INFO runtime-status=%08x\n", unsigned(status));
    std::fflush(log_);
    if (status != 0 || !runtime_->kernel_state() || !runtime_->memory() ||
        !runtime_->function_dispatcher() || !runtime_->graphics_system())
      return Fail("runtime-setup");
    auto* graphics = static_cast<GraphicsSystem*>(runtime_->graphics_system());
    if (!graphics->provider() || !graphics->presenter() || !graphics->command_processor())
      return Fail("guest-gpu-objects");
    Report("PASS", "runtime-and-guest-gpu-objects");
    presenter_ = graphics->presenter();
    window_ = rex::ui::Window::Create(app_context(), "Table Tennis Tegra Guest Swap", 1280, 720);
    if (!window_ || !window_->Open() || window_->phase() != rex::ui::Window::Phase::kOpen)
      return Fail("native-window");
    window_->SetPresenter(presenter_);
    Report("PASS", "window-attached");

    auto* mem = runtime_->memory();
    alias_ = mem->SystemHeapAlloc(kPage, kPage, rex::memory::kSystemHeapPhysical);
    if (!alias_) return Fail("physical-allocation");
    const uint32_t physical = mem->GetPhysicalAddress(alias_);
    if (!physical || physical > 0x20000000u - kPage || physical % kPage)
      return Fail("physical-address");
    auto* bytes = mem->TranslatePhysical<uint8_t*>(physical);
    auto* mirror = mem->TranslateVirtual<uint8_t*>(alias_);
    std::memset(bytes, 0xA5, kPage);
    if (mirror[kOutput] != 0xA5) return Fail("physical-alias");
    Report("PASS", "physical-ring-and-alias");

    auto* mmio = rex::runtime::MMIOHandler::global_handler();
    if (!mmio || !mmio->LookupRange(kWritePointer)) return Fail("mmio-range");
    uint32_t value = 0;
    if (!mmio->CheckLoad(kMMIO + 0x0F00 * 4, &value) || value != 0x08100748)
      return Fail("mmio-register-read");
    Report("PASS", "mmio-range-and-register-read");

    // Ring capacity 2^(8+3) bytes; use one bounded non-wrapping batch
    // so immediate shader payloads are contiguous, and never mutate in-flight data.
    graphics->InitializeRingBuffer(physical, 8);
    graphics->EnableReadPointerWriteBack(physical + kReadback, 6);
    auto write_be = [&](uint32_t offset, uint32_t word) {
      for (unsigned i = 0; i < 4; ++i) bytes[offset + i] = uint8_t(word >> (24 - 8 * i));
    };
    // Oversized triangle covers every pixel in the clipped 64x64 viewport.
    constexpr float verts[] = {-2,-2,0.5f,1, 6,-2,0.5f,1, -2,6,0.5f,1};
    // SDK GetResolveInfo requires vf0 with exactly 3 float2 screen vertices.
    constexpr float rect[] = {0,0, 64,0, 0,64};
    for (uint32_t i = 0; i < std::size(verts); ++i)
      write_be(kVertices + i*4, std::bit_cast<uint32_t>(verts[i]));
    for (uint32_t i = 0; i < std::size(rect); ++i)
      write_be(kRect + i*4, std::bit_cast<uint32_t>(rect[i]));
    write_be(kReadback, 0);
    write_be(kProgress, 0);
    std::vector<uint32_t> ring;
    auto reg = [&](uint32_t index, uint32_t value) {
      ring.push_back(MakePacketType0(index, 1));
      ring.push_back(value);
    };
    auto fReg = [&](uint32_t index, float value) {
      reg(index, std::bit_cast<uint32_t>(value));
    };
    auto fetch = [&](uint32_t offset, uint32_t words) {
      reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
          (physical + offset) | uint32_t(FetchConstantType::kVertex));
      reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1,
          (words << 2) | uint32_t(Endian::k8in32));
    };
    auto shader = [&](ShaderType type, const auto& code) {
      ring.push_back(MakePacketType3(PM4_IM_LOAD_IMMEDIATE, std::size(code) + 2));
      ring.push_back(uint32_t(type));
      ring.push_back(std::size(code));
      ring.insert(ring.end(), std::begin(code), std::end(code));
    };
    auto draw = [&](PrimitiveType primitive) {
      reg::VGT_DRAW_INITIATOR initiator{};
      initiator.prim_type = primitive;
      initiator.source_select = SourceSelect::kAutoIndex;
      initiator.num_indices = 3;
      ring.push_back(MakePacketType3(PM4_DRAW_INDX_2, 1));
      ring.push_back(initiator.value);
    };
    auto progress = [&](uint32_t value) {
      ring.push_back(MakePacketType3(PM4_MEM_WRITE, 2));
      ring.push_back((physical + kProgress) | uint32_t(Endian::k8in32));
      ring.push_back(value);
    };
    reg(XE_GPU_REG_RB_SURFACE_INFO, kWidth);
    reg(XE_GPU_REG_RB_COLOR_INFO, uint32_t(ColorRenderTargetFormat::k_8_8_8_8) << 16);
    reg(XE_GPU_REG_RB_COLOR_MASK, 15);
    reg(XE_GPU_REG_RB_BLENDCONTROL0, 0x00010001);
    reg(XE_GPU_REG_RB_COLORCONTROL, 0);
    reg(XE_GPU_REG_RB_DEPTHCONTROL, 0);
    reg(XE_GPU_REG_PA_SU_SC_MODE_CNTL, 0);
    reg(XE_GPU_REG_PA_CL_CLIP_CNTL, 1u << 19);  // D3D clip depth [0,1].
    reg(XE_GPU_REG_PA_CL_VTE_CNTL, 0x43F); // all viewport scale/offsets and W.
    reg(XE_GPU_REG_PA_SU_VTX_CNTL, uint32_t(PixelCenter::kOGLHalf));
    reg(XE_GPU_REG_PA_SC_SCREEN_SCISSOR_TL, 0);
    reg(XE_GPU_REG_PA_SC_SCREEN_SCISSOR_BR, kWidth | (kHeight << 16));
    reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0x80000000);
    reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, kWidth | (kHeight << 16));
    fReg(XE_GPU_REG_PA_CL_VPORT_XSCALE, 32.0f);
    fReg(XE_GPU_REG_PA_CL_VPORT_XOFFSET, 32.0f);
    fReg(XE_GPU_REG_PA_CL_VPORT_YSCALE, -32.0f);
    fReg(XE_GPU_REG_PA_CL_VPORT_YOFFSET, 32.0f);
    fReg(XE_GPU_REG_PA_CL_VPORT_ZSCALE, 1.0f);
    fReg(XE_GPU_REG_PA_CL_VPORT_ZOFFSET, 0.0f);
    reg(XE_GPU_REG_VGT_MIN_VTX_INDX, 0);
    reg(XE_GPU_REG_VGT_MAX_VTX_INDX, 2);
    reg(XE_GPU_REG_VGT_INDX_OFFSET, 0);
    reg(XE_GPU_REG_VGT_OUTPUT_PATH_CNTL, 0);
    reg(XE_GPU_REG_SQ_VS_CONST, 0x000FF000);
    reg(XE_GPU_REG_SQ_PS_CONST, 0x000FF100);
    reg(XE_GPU_REG_SQ_PROGRAM_CNTL, 1); // two VS GPRs, one PS GPR.
    reg(XE_GPU_REG_SQ_CONTEXT_MISC, 0);
    shader(ShaderType::kVertex, kVertex);
    shader(ShaderType::kPixel, kPixel);
    progress(1);
    auto pass = [&](uint32_t dst, float red_blue, uint32_t mark) {
      reg(XE_GPU_REG_RB_MODECONTROL, uint32_t(EdramMode::kColorDepth));
      fetch(kVertices, 12);
      fReg(XE_GPU_REG_SHADER_CONSTANT_256_X, red_blue);
      fReg(XE_GPU_REG_SHADER_CONSTANT_256_Y, 1.0f);
      fReg(XE_GPU_REG_SHADER_CONSTANT_256_Z, red_blue);
      fReg(XE_GPU_REG_SHADER_CONSTANT_256_W, 1.0f);
      draw(PrimitiveType::kTriangleList);
      progress(mark);
      reg(XE_GPU_REG_RB_MODECONTROL, uint32_t(EdramMode::kCopy));
      fetch(kRect, 6);
      reg(XE_GPU_REG_RB_COPY_CONTROL, uint32_t(CopyCommand::kRaw) << 20);
      reg(XE_GPU_REG_RB_COPY_DEST_BASE, physical + dst);
      reg(XE_GPU_REG_RB_COPY_DEST_PITCH, kWidth | (kHeight << 16));
      reg(XE_GPU_REG_RB_COPY_DEST_INFO, uint32_t(ColorFormat::k_8_8_8_8) << 7);
      draw(PrimitiveType::kRectangleList);
      progress(mark + 1);
    };
    auto swap = [&](uint32_t dst, uint32_t mark) {
      xe_gpu_texture_fetch_t tex{};
      tex.type = FetchConstantType::kTexture;
      tex.clamp_x = tex.clamp_y = tex.clamp_z = ClampMode::kClampToEdge;
      tex.pitch = kWidth >> 5;
      tex.tiled = 1;
      tex.format = TextureFormat::k_8_8_8_8;
      tex.endianness = Endian::kNone;
      tex.base_address = (physical + dst) >> 12;
      tex.size_2d.width = kWidth - 1;
      tex.size_2d.height = kHeight - 1;
      tex.swizzle = XE_GPU_MAKE_TEXTURE_SWIZZLE(R,G,B,A);
      tex.mag_filter = TextureFilter::kPoint;
      tex.min_filter = TextureFilter::kPoint;
      tex.mip_filter = TextureFilter::kBaseMap;
      tex.dimension = DataDimension::k2DOrStacked;
      ring.push_back(MakePacketType0(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, 6));
      ring.insert(ring.end(), {tex.dword_0,tex.dword_1,tex.dword_2,
                               tex.dword_3,tex.dword_4,tex.dword_5});
      ring.push_back(MakePacketType3(PM4_XE_SWAP, 4));
      ring.insert(ring.end(), {kSwapSignature, physical + dst, kWidth, kHeight});
      progress(mark);
    };
    pass(kOutput, 1.0f, 2);
    swap(kOutput, 6);
    endpoints_[0] = uint32_t(ring.size());
    pass(kOutput2, 0.0f, 4);
    swap(kOutput2, 7);
    endpoints_[1] = uint32_t(ring.size());
    if (!endpoints_[0] || endpoints_[0] >= endpoints_[1] || endpoints_[1] >= kRingWords)
      return Fail("ring-size");
    for (uint32_t i = 0; i < ring.size(); ++i) write_be(i * 4, ring[i]);
    mirror_ = mirror;
    mmio_ = mmio;
    std::fprintf(log_, "TT_GSWAP INFO endpoints=%u,%u physical=%08x\n",
                 endpoints_[0], endpoints_[1], physical);
    std::fflush(log_);
    active_ = this;
    return Submit();
  }

  // Tick runs on the UI thread, allowing window paint events between phases.
  void Tick() {
    if (finished_) return;
    const auto now = std::chrono::steady_clock::now();
    const auto read = [&](uint32_t offset) {
      return __builtin_bswap32(*reinterpret_cast<volatile const uint32_t*>(mirror_ + offset));
    };
    const auto pointer = read(kReadback), marker = read(kProgress);
    if (!consumed_) {
      if (pointer == endpoints_[phase_] && marker == 6 + phase_) {
        std::fprintf(log_, "TT_GSWAP INFO phase=%u pointer=%u marker=%u\n",
                     phase_, pointer, marker);
        std::fflush(log_);
        Report("PASS", phase_ ? "green-swap-consumed" : "white-swap-consumed");
        consumed_ = true;
        consumed_at_ = now;
        presenter_->RequestUIPaintFromUIThread();
      } else if (now - submitted_at_ > std::chrono::seconds(60)) {
        Fail("swap-timeout");
        finished_ = true;
        app_context().RequestDeferredQuit();
      }
      return;
    }
    presenter_->RequestUIPaintFromUIThread();
    if (now - consumed_at_ < std::chrono::seconds(3)) return;
    if (phase_ == 0) {
      ++phase_;
      if (!Submit()) {
        finished_ = true;
        app_context().RequestDeferredQuit();
      }
      return;
    }
    success_ = true;
    finished_ = true;
    Report("PASS", "both-swap-phases-consumed");
    Report("INFO", "physical presentation requires human confirmation");
    app_context().RequestDeferredQuit();
  }

  static GuestSwapApp* active_;
 protected:
  void OnDestroy() override {
    active_ = nullptr;
    if (window_) {
      window_->SetPresenter(nullptr);
      window_->RequestClose();
      window_.reset();
      Report("PASS", "window-detached");
    }
    if (runtime_) {
      // Runtime owns the worker, kernel and memory; shutdown joins workers
      // before destroying memory even on the timeout/failure path.
      Report("BEGIN", "runtime-shutdown");
      // Runtime stops the worker before releasing its physical memory.
      runtime_->Shutdown();
      runtime_.reset();
      alias_ = 0;
      Report("PASS", "runtime-shutdown");
    }
    if (log_) {
      if (success_) Report("PASS", "guest-swap-probe-complete");
      std::fclose(log_);
      log_ = nullptr;
    }
  }

 private:
  bool Submit() {
    consumed_ = false;
    submitted_at_ = std::chrono::steady_clock::now();
    Report("BEGIN", phase_ ? "submit-green-swap" : "submit-white-swap");
    return mmio_->CheckStore(kWritePointer, endpoints_[phase_]) || Fail("mmio-submit");
  }
  bool Fail(const char* stage) { success_ = false; Report("FAIL", stage); return false; }
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_GSWAP %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_GSWAP {} {}", state, stage);
  }
  std::unique_ptr<rex::Runtime> runtime_;
  std::unique_ptr<rex::ui::Window> window_;
  rex::ui::Presenter* presenter_ = nullptr;
  rex::runtime::MMIOHandler* mmio_ = nullptr;
  uint8_t* mirror_ = nullptr;
  uint32_t endpoints_[2]{};
  uint32_t phase_ = 0;
  bool consumed_ = false, finished_ = false;
  std::chrono::steady_clock::time_point submitted_at_{}, consumed_at_{};
  std::FILE* log_ = nullptr;
  uint32_t alias_ = 0;
  bool success_ = false;
};
GuestSwapApp* GuestSwapApp::active_ = nullptr;
}  // namespace
extern "C" void RexSwitchUITick(void) {
  if (GuestSwapApp::active_) GuestSwapApp::active_->Tick();
}
REX_DEFINE_APP(tt_tegra_guest_swap, GuestSwapApp::Create)
