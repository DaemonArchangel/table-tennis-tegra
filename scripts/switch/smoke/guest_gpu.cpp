// SPDX-License-Identifier: MIT
// Test 005B: real kernel-backed Xenos/Vulkan worker and MMIO callback submission.
// No retail assets, no guest shader, no clock overrides.
#include <array>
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

extern "C" const char* RexSwitchLogDir(void);

namespace {
using namespace rex::graphics;
using namespace rex::graphics::xenos;
constexpr uint32_t kPage = 4096;
constexpr uint32_t kRingWords = 32;
constexpr uint32_t kReadback = 256;
constexpr uint32_t kOutput = 512;
constexpr uint32_t kMMIO = 0x7FC80000;
constexpr uint32_t kWritePointer = kMMIO + 0x01C5 * 4;

class GuestGpuApp final : public rex::ui::WindowedApp {
 public:
  explicit GuestGpuApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-guest-gpu") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<GuestGpuApp>(ctx);
  }

  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-guest-gpu.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) return false;
    Report("BEGIN", "0.5.1");
    Report("INFO", "real Runtime and Vulkan Xenos worker; MMIO callback, no guest draw");
    Report("BEGIN", "runtime-setup");
    rex::RuntimeConfig config{};
    config.graphics = rex::system::LoadGpuPlugin("xenos", "vulkan");
    if (!config.graphics) return Fail("load-xenos-vulkan");
    // Match the previously validated presentation-capable provider, but do
    // not open a window. No title or game data is mounted.
    runtime_ = std::make_unique<rex::Runtime>(std::filesystem::path{});
    runtime_->set_app_context(&app_context());
    const auto status = runtime_->Setup(std::move(config));
    std::fprintf(log_, "TT_GUEST_GPU INFO runtime-status=%08x\n", unsigned(status));
    std::fflush(log_);
    if (status != 0 || !runtime_->kernel_state() || !runtime_->memory() ||
        !runtime_->function_dispatcher() || !runtime_->graphics_system())
      return Fail("runtime-setup");
    auto* graphics = static_cast<GraphicsSystem*>(runtime_->graphics_system());
    if (!graphics->provider() || !graphics->presenter() || !graphics->command_processor())
      return Fail("guest-gpu-objects");
    Report("PASS", "runtime-and-guest-gpu-objects");

    auto* mem = runtime_->memory();
    alias_ = mem->SystemHeapAlloc(kPage, kPage, rex::memory::kSystemHeapPhysical);
    if (!alias_) return Fail("physical-allocation");
    const uint32_t physical = mem->GetPhysicalAddress(alias_);
    if (!physical || physical >= 0x20000000u || physical % kPage)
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

    // Configure the real primary ring (2^(4+3) bytes = 32 words).
    // All writes to the ring are made before the atomic write-pointer update.
    graphics->InitializeRingBuffer(physical, 4);
    graphics->EnableReadPointerWriteBack(physical + kReadback, 6);
    auto put = [&](uint32_t index, uint32_t word) {
      for (unsigned i = 0; i < 4; ++i)
        bytes[(index % kRingWords) * 4 + i] = uint8_t(word >> (24 - 8 * i));
    };
    // Poll the actual guest writeback word using the same guest-visible
    // volatile access style as recompiled code. This is a functional test,
    // not a claim of C++ data-race freedom for the SDK's writeback mechanism.
    auto wait_pointer = [&](uint32_t expected) {
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
      const auto* p = reinterpret_cast<volatile const uint32_t*>(mirror + kReadback);
      uint32_t observed = 0;
      do {
        observed = __builtin_bswap32(*p);
        if (observed == expected) {
          std::fprintf(log_, "TT_GUEST_GPU INFO read-pointer=%u\n", observed);
          std::fflush(log_);
          return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      } while (std::chrono::steady_clock::now() < deadline);
      std::fprintf(log_, "TT_GUEST_GPU INFO timeout read-pointer=%u expected=%u\n", observed, expected);
      std::fflush(log_);
      return false;
    };

    Report("BEGIN", "first-mmio-submit");
    // 28 words, leaving a gap before the wrap. Type-0 + Type-3 + NOP padding.
    put(0, MakePacketType0(XE_GPU_REG_SCRATCH_REG2, 1));
    put(1, 0x12345678);
    put(2, MakePacketType3(PM4_REG_TO_MEM, 2));
    put(3, XE_GPU_REG_SCRATCH_REG2);
    put(4, (physical + kOutput) | uint32_t(Endian::k8in32));
    for (uint32_t i = 5; i < 28; ++i) put(i, MakePacketType2());
    if (!mmio->CheckStore(kWritePointer, 28) || !wait_pointer(28))
      return Fail("first-mmio-submit");
    Report("PASS", "first-mmio-submit-and-readback");

    Report("BEGIN", "wrapped-mmio-submit");
    // Header at index 31 and payload at indices 0..2. Readback finishes at 4.
    put(28, MakePacketType0(XE_GPU_REG_SCRATCH_REG2, 1));
    put(29, 0x89ABCDEF);
    put(30, MakePacketType2());
    put(31, MakePacketType3(PM4_MEM_WRITE, 3));
    put(0, (physical + kOutput + 4) | uint32_t(Endian::k8in32));
    put(1, 0xAABBCCDD);
    put(2, 0x10203040);
    put(3, MakePacketType2());
    if (!mmio->CheckStore(kWritePointer, 4) || !wait_pointer(4))
      return Fail("wrapped-mmio-submit");
    Report("PASS", "wrapped-mmio-submit-and-readback");

    // Stop worker and vsync threads before checking ordinary memory and
    // registers, and before releasing the ring or destroying KernelState.
    Report("BEGIN", "graphics-shutdown");
    graphics->Shutdown();
    Report("PASS", "graphics-shutdown");
    constexpr std::array<uint8_t, 16> expected{
        0x12,0x34,0x56,0x78, 0xAA,0xBB,0xCC,0xDD,
        0x10,0x20,0x30,0x40, 0xA5,0xA5,0xA5,0xA5};
    if (std::memcmp(mirror + kOutput, expected.data(), expected.size()) ||
        mirror[kOutput - 1] != 0xA5 ||
        (*graphics->register_file())[XE_GPU_REG_SCRATCH_REG2] != 0x89ABCDEF)
      return Fail("worker-output-and-canaries");
    Report("PASS", "worker-output-and-canaries");
    mem->SystemHeapFree(alias_);
    alias_ = 0;
    Report("PASS", "physical-ring-release");
    success_ = true;
    app_context().RequestDeferredQuit();
    return true;
  }

 protected:
  void OnDestroy() override {
    if (runtime_) {
      // Runtime owns the worker, kernel and memory; shutdown joins workers
      // before destroying memory even on the timeout/failure path.
      Report("BEGIN", "runtime-shutdown");
      runtime_->Shutdown();
      runtime_.reset();
      alias_ = 0;
      Report("PASS", "runtime-shutdown");
    }
    if (log_) {
      if (success_) Report("PASS", "guest-gpu-probe-complete");
      std::fclose(log_);
      log_ = nullptr;
    }
  }

 private:
  bool Fail(const char* stage) { success_ = false; Report("FAIL", stage); return false; }
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_GUEST_GPU %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_GUEST_GPU {} {}", state, stage);
  }
  std::unique_ptr<rex::Runtime> runtime_;
  std::FILE* log_ = nullptr;
  uint32_t alias_ = 0;
  bool success_ = false;
};
}  // namespace
REX_DEFINE_APP(tt_tegra_guest_gpu, GuestGpuApp::Create)
