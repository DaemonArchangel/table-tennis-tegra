// SPDX-License-Identifier: MIT
// Test 004B: execute actual ReXGlue-generated synthetic PPC functions.
// The generated translation unit is built unchanged; expected values are independent.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "ppc_test_decls.h"
#include <rex/system/function_dispatcher.h>
#include <rex/system/thread_state.h>
#include <rex/system/xmemory.h>
#include <rex/ui/windowed_app.h>
#include <rex/logging.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
constexpr uint32_t kCode = static_cast<uint32_t>(REX_CODE_BASE);
constexpr uint32_t kCodeSize = static_cast<uint32_t>(REX_CODE_SIZE);
constexpr uint32_t kImage = static_cast<uint32_t>(REX_IMAGE_BASE);
constexpr uint32_t kImageSize = static_cast<uint32_t>(REX_IMAGE_SIZE);
static_assert(kCode == 0x82010000 && kImage == kCode);
constexpr uint32_t kStackSize = 0x4000;
constexpr uint64_t kSavedLR = 0x8877665544332211ULL;
constexpr uint64_t kNonvolatile = 0xA1B2C3D4E5F60718ULL;
struct Entry { uint32_t address; PPCFunc* fn; };
const Entry entries[] = {
    {kCode, &tt_fixture_82010000},
    {kCode + 8, &tt_fixture_82010008},
    {kCode + 20, &tt_fixture_82010014},
};

class CodegenApp final : public rex::ui::WindowedApp {
 public:
  explicit CodegenApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-codegen") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<CodegenApp>(ctx);
  }
  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-codegen.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) {
      std::fprintf(stderr, "TT_CODEGEN FAIL opening %s\n", path.c_str());
      return false;
    }
    Report("BEGIN", "0.4.1");
    Report("INFO", "original synthetic PPC; actual host-generated C++");
    memory_ = std::make_unique<rex::memory::Memory>();
    if (!memory_->Initialize()) return Fail("guest-memory-init");
    Report("PASS", "guest-memory-init");
    stack_ = memory_->SystemHeapAlloc(kStackSize, 4096);
    data_ = memory_->SystemHeapAlloc(4096, 4096);
    if (!stack_ || !data_) return Fail("guest-allocations");
    Report("PASS", "guest-allocations");
    if (!Run()) return false;
    success_ = true;
    app_context().RequestDeferredQuit();
    return true;
  }

 protected:
  void OnDestroy() override {
    if (memory_) {
      if (table_) {
        Report("BEGIN", "function-table-release");
        if (!memory_->DestroyFunctionTable(kCode)) {
          success_ = false;
          Report("FAIL", "function-table-release");
        } else {
          Report("PASS", "function-table-release");
        }
      }
      if (data_) memory_->SystemHeapFree(data_);
      if (stack_) memory_->SystemHeapFree(stack_);
      memory_.reset();
      Report("PASS", "memory-shutdown");
    }
    if (log_) {
      if (success_) Report("PASS", "generated-ppc-probe-complete");
      std::fclose(log_);
      log_ = nullptr;
    }
  }
 private:
  bool Run() {
    using rex::runtime::FunctionDispatcher;
    using rex::runtime::ThreadState;
    FunctionDispatcher dispatcher(memory_.get(), nullptr);
    Report("BEGIN", "generated-function-table");
    if (!dispatcher.InitializeFunctionTable(kCode, kCodeSize, kImage, kImageSize, true))
      return Fail("function-table-init");
    table_ = true;
    for (const auto& entry : entries) {
      if (!dispatcher.SetFunction(entry.address, entry.fn) ||
          dispatcher.GetFunction(entry.address) != entry.fn)
        return Fail("generated-function-registration");
      const uint32_t slot = kImage + kImageSize + (entry.address - kCode) * 2;
      if (*memory_->TranslateVirtual<PPCFunc**>(slot) != entry.fn)
        return Fail("guest-function-table");
    }
    Report("PASS", "generated-function-table");
    const uint32_t sp = stack_ + kStackSize - 256;
    ThreadState guest(17, sp, 0, memory_.get());
    auto* ctx = guest.context();
    auto* prior = ThreadState::Get();
    ctx->lr = kSavedLR;
    ctx->r14.u64 = kNonvolatile;
    auto invoke = [&](const char* name, uint32_t address, uint64_t a, uint64_t b,
                      size_t count, uint64_t expected) {
      uint64_t args[] = {a, b};
      Report("BEGIN", name);
      const uint64_t actual = dispatcher.Execute(&guest, address, args, count);
      std::fprintf(log_, "TT_CODEGEN INFO %s actual=%016llx expected=%016llx\n",
                   name, static_cast<unsigned long long>(actual),
                   static_cast<unsigned long long>(expected));
      std::fflush(log_);
      if (actual != expected) return Fail(name);
      if (ctx->r1.u64 != sp || ctx->lr != kSavedLR || ctx->r14.u64 != kNonvolatile ||
          ThreadState::Get() != prior)
        return Fail("dispatcher-restoration");
      Report("PASS", name);
      return true;
    };
    if (!invoke("generated-add64", kCode, 0x100000000ULL, 0x23, 2, 0x100000023ULL) ||
        !invoke("generated-add-wrap", kCode, UINT64_MAX, 1, 2, 0))
      return false;
    auto* bytes = memory_->TranslateVirtual<uint8_t*>(data_);
    std::memset(bytes, 0xA5, 16);
    if (!invoke("generated-stw-lwz", kCode + 8, 0x12345678ABCDEF01ULL,
                data_ + 4, 2, 0xABCDEF01ULL))
      return false;
    constexpr std::array<uint8_t, 16> expected = {
        0xA5,0xA5,0xA5,0xA5,0xAB,0xCD,0xEF,0x01,
        0xA5,0xA5,0xA5,0xA5,0xA5,0xA5,0xA5,0xA5};
    std::fprintf(log_, "TT_CODEGEN INFO stored-bytes=%02x%02x%02x%02x\n",
                 unsigned(bytes[4]), unsigned(bytes[5]), unsigned(bytes[6]), unsigned(bytes[7]));
    std::fflush(log_);
    if (std::memcmp(bytes, expected.data(), expected.size()) != 0)
      return Fail("guest-endian-and-canaries");
    Report("PASS", "guest-endian-and-canaries");
    if (!invoke("generated-addi-negative", kCode + 20, 9, 0, 1, 4) ||
        !invoke("generated-addi-underflow", kCode + 20, 2, 0, 1, UINT64_MAX - 2))
      return false;
    Report("PASS", "dispatcher-restoration");
    return true;
  }
  bool Fail(const char* stage) {
    success_ = false;
    Report("FAIL", stage);
    return false;
  }
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_CODEGEN %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_CODEGEN {} {}", state, stage);
  }
  std::unique_ptr<rex::memory::Memory> memory_;
  std::FILE* log_ = nullptr;
  uint32_t stack_ = 0;
  uint32_t data_ = 0;
  bool table_ = false;
  bool success_ = false;
};
}  // namespace
REX_DEFINE_APP(tt_tegra_codegen, CodegenApp::Create)
