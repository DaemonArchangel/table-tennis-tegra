// SPDX-License-Identifier: MIT
// Test 005A: exercise the SDK's real synchronous PM4 decoder, not Vulkan draws.
// Backend-only virtual methods abort if reached; no successful no-op stubs.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <string>

#include <rex/graphics/command_processor.h>
#include <rex/graphics/graphics_system.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <rex/ui/windowed_app.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
using namespace rex::graphics;
constexpr uint32_t kPage = 4096;
constexpr uint32_t kRing = 128;
constexpr uint32_t kWriteback = 256;
constexpr uint32_t kOutput = 512;

class ProbeGraphics final : public GraphicsSystem {
 public:
  explicit ProbeGraphics(rex::memory::Memory* memory) { memory_ = memory; }
  std::string name() const override { return "PM4 synchronous test"; }
 protected:
  void CreateProvider(bool) override { std::abort(); }
  std::unique_ptr<CommandProcessor> CreateCommandProcessor() override { std::abort(); }
};

class ProbeProcessor final : public CommandProcessor {
 public:
  explicit ProbeProcessor(ProbeGraphics* graphics) : CommandProcessor(graphics, nullptr) {}
  // Bounded valid packets; preserve a spare dword so empty != full.
  bool Run(uint8_t* bytes, uint32_t start, std::initializer_list<uint32_t> words) {
    if (words.size() * 4 >= kRing || start >= kRing || start % 4) return false;
    std::memset(bytes, 0, kRing);
    uint32_t end = start;
    for (uint32_t word : words) {
      for (unsigned i = 0; i < 4; ++i) bytes[end + i] = uint8_t(word >> (24 - 8 * i));
      end = (end + 4) % kRing;
    }
    rex::memory::RingBuffer reader(bytes, kRing);
    reader.set_read_offset(start);
    reader.set_write_offset(end);
    for (size_t i = 0; reader.read_count() && i < words.size(); ++i) {
      const uint32_t before = reader.read_count();
      if (!ExecutePacket(&reader) || reader.read_count() >= before) return false;
    }
    return reader.empty() && reader.read_offset() == end;
  }
  void IssueSwap(uint32_t, uint32_t, uint32_t) override { std::abort(); }
 protected:
  bool SetupContext() override { std::abort(); }
  void ShutdownContext() override { std::abort(); }
  Shader* LoadShader(xenos::ShaderType, uint32_t, const uint32_t*, uint32_t) override {
    std::abort();
  }
  bool IssueDraw(xenos::PrimitiveType, uint32_t, IndexBufferInfo*, bool) override {
    std::abort();
  }
  bool IssueCopy() override { std::abort(); }
};

class Pm4App final : public rex::ui::WindowedApp {
 public:
  explicit Pm4App(rex::ui::WindowedAppContext& ctx) : WindowedApp(ctx, "tt-tegra-pm4") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<Pm4App>(ctx);
  }
  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-pm4.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) return false;
    Report("BEGIN", "0.5.0");
    Report("INFO", "synchronous SDK packet decoder; no GPU worker, MMIO or Vulkan draw");
    memory_ = std::make_unique<rex::memory::Memory>();
    if (!memory_->Initialize()) return Fail("guest-memory-init");
    Report("PASS", "guest-memory-init");
    alias_ = memory_->SystemHeapAlloc(kPage, kPage, rex::memory::kSystemHeapPhysical);
    if (!alias_) return Fail("physical-allocation");
    const uint32_t physical = memory_->GetPhysicalAddress(alias_);
    if (physical >= 0x20000000u || physical % kPage) return Fail("physical-address");
    auto* bytes = memory_->TranslatePhysical<uint8_t*>(physical);
    auto* mirror = memory_->TranslateVirtual<uint8_t*>(alias_);
    std::memset(bytes, 0xA5, kPage);
    if (mirror[kOutput] != 0xA5) return Fail("physical-alias");
    Report("PASS", "physical-allocation-and-alias");
    if (!Run(bytes, mirror, physical)) return false;
    success_ = true;
    app_context().RequestDeferredQuit();
    return true;
  }
 protected:
  void OnDestroy() override {
    if (memory_) {
      if (alias_) memory_->SystemHeapFree(alias_);
      memory_.reset();
      Report("PASS", "memory-shutdown");
    }
    if (log_) {
      if (success_) Report("PASS", "pm4-probe-complete");
      std::fclose(log_);
      log_ = nullptr;
    }
  }
 private:
  bool Run(uint8_t* bytes, uint8_t* mirror, uint32_t physical) {
    auto graphics = std::make_unique<ProbeGraphics>(memory_.get());
    auto cp = std::make_unique<ProbeProcessor>(graphics.get());
    auto& regs = *graphics->register_file();
    constexpr uint32_t r0 = XE_GPU_REG_SCRATCH_REG0;
    constexpr uint32_t r1 = XE_GPU_REG_SCRATCH_REG1;
    constexpr uint32_t r2 = XE_GPU_REG_SCRATCH_REG2;
    using namespace xenos;
    Report("BEGIN", "type0-sequential-wrap");
    // Header at the last dword; payload wraps across ring end.
    if (!cp->Run(bytes, kRing - 4, {MakePacketType0(r0, 3), 0x12345678,
                                  0xABCDEF01, 0xDEADBEEF}) ||
        regs[r0] != 0x12345678 || regs[r1] != 0xABCDEF01 || regs[r2] != 0xDEADBEEF)
      return Fail("type0-sequential-wrap");
    Report("PASS", "type0-sequential-wrap");
    Report("BEGIN", "type0-repeat-register");
    // Pinned MakePacketType0 ignores its one_reg parameter. Encode bit 15
    // explicitly, as the actual decoder reads that bit.
    if (!cp->Run(bytes, 0, {MakePacketType0(r1, 2) | 0x8000u, 0x11111111, 0x22222222}) ||
        regs[r0] != 0x12345678 || regs[r1] != 0x22222222 || regs[r2] != 0xDEADBEEF)
      return Fail("type0-repeat-register");
    Report("PASS", "type0-repeat-register");
    Report("BEGIN", "type1-and-type2");
    if (!cp->Run(bytes, 0, {MakePacketType1(r0, r2), 0x01020304, 0x55667788,
                           MakePacketType2()}) ||
        regs[r0] != 0x01020304 || regs[r1] != 0x22222222 || regs[r2] != 0x55667788)
      return Fail("type1-and-type2");
    Report("PASS", "type1-and-type2");
    Report("BEGIN", "scratch-writeback");
    if (!cp->Run(bytes, 0, {MakePacketType0(XE_GPU_REG_SCRATCH_ADDR, 1), physical + kWriteback,
                           MakePacketType0(XE_GPU_REG_SCRATCH_UMSK, 1), 1,
                           MakePacketType0(r0, 2), 0x89ABCDEF, 0x10203040}))
      return Fail("scratch-writeback-decode");
    constexpr uint8_t scratch[] = {0x89,0xAB,0xCD,0xEF,0xA5,0xA5,0xA5,0xA5};
    if (regs[r0] != 0x89ABCDEF || regs[r1] != 0x10203040 ||
        std::memcmp(mirror + kWriteback, scratch, sizeof(scratch)) != 0)
      return Fail("scratch-writeback");
    Report("PASS", "scratch-writeback");
    Report("BEGIN", "type3-mem-write");
    if (!cp->Run(bytes, kRing - 8, {
            MakePacketType3(PM4_MEM_WRITE, 3),
            (physical + kOutput) | uint32_t(Endian::k8in32), 0x11223344, 0xAABBCCDD,
            MakePacketType3(PM4_REG_TO_MEM, 2),
            r2, (physical + kOutput + 8) | uint32_t(Endian::k8in32),
            MakePacketType2()}))
      return Fail("type3-decode");
    constexpr uint8_t expected[] = {0x11,0x22,0x33,0x44,0xAA,0xBB,0xCC,0xDD,
                                    0x55,0x66,0x77,0x88,0xA5,0xA5,0xA5,0xA5};
    if (std::memcmp(mirror + kOutput, expected, sizeof(expected)) != 0 ||
        mirror[kOutput - 1] != 0xA5)
      return Fail("type3-memory-and-canaries");
    Report("PASS", "type3-mem-write-and-reg-to-mem");
    Report("PASS", "physical-endianness-and-canaries");
    // No worker was initialized. Destroy the synchronous decoder directly,
    // rather than invoking Shutdown (which waits on a worker thread).
    cp.reset();
    graphics.reset();
    Report("PASS", "decoder-destroyed");
    return true;
  }
  bool Fail(const char* stage) { success_ = false; Report("FAIL", stage); return false; }
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_PM4 %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_PM4 {} {}", state, stage);
  }
  std::unique_ptr<rex::memory::Memory> memory_;
  std::FILE* log_ = nullptr;
  uint32_t alias_ = 0;
  bool success_ = false;
};
}  // namespace
REX_DEFINE_APP(tt_tegra_pm4, Pm4App::Create)
