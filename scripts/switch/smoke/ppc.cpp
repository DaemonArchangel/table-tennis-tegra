// SPDX-License-Identifier: MIT
// Test 004A: hand-authored PPC ABI fixture, not generated retail PPC code.
// Runs without creating a graphics provider or using game data.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>

#include <rex/logging.h>
#include <rex/ppc/function.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/thread_state.h>
#include <rex/system/xmemory.h>
#include <rex/ui/windowed_app.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
constexpr uint32_t kCode = 0x82000000;
constexpr uint32_t kCodeSize = 0x1000;
constexpr uint32_t kImageSize = 0x10000;
constexpr uint32_t kStackSize = 0x4000;
constexpr uint64_t kReturn = 0x1122334455667788ULL;
constexpr uint64_t kSavedLR = 0x8877665544332211ULL;
constexpr uint64_t kNonvolatile = 0xA1B2C3D4E5F60718ULL;

// Deliberately use the exact generated-function signature and ABI helper.
// Return a distinctive value only if all register/stack and TLS checks pass.
REX_FUNC(AbiCallee) {
  using rex::ppc::ArgTranslator;
  auto* ts = rex::runtime::ThreadState::Get();
  if (!ts || ts->context() != &ctx || ts->thread_id() != 17 ||
      ctx.lr != 0xBCBCBCBC || ctx.r14.u64 != kNonvolatile) {
    ctx.r3.u64 = 0xBAD00001;
    return;
  }
  for (size_t i = 0; i < 9; ++i) {
    if (ArgTranslator::GetIntegerArgumentValue(ctx, base, i) != (0x12340000u + i)) {
      ctx.r3.u64 = 0xBAD00002 + i;
      return;
    }
  }
  auto* arg_bytes = rex::memory::GuestPtr<uint8_t*>(base, ctx.r1.u32 + 0x54);
  if (arg_bytes[0] != 0x12 || arg_bytes[1] != 0x34 ||
      arg_bytes[2] != 0 || arg_bytes[3] != 8) {
    ctx.r3.u64 = 0xBAD00010;
    return;
  }
  ctx.r3.u64 = kReturn;
}

REX_FUNC(ArithmeticCallee) {
  (void)base;
  const auto a = ctx.r3.u64;
  const auto b = ctx.r4.u64;
  ctx.r5.u64 = a + b;
  ctx.xer.ca = ctx.r5.u64 < a;
  ctx.xer.so = 1;
  ctx.cr0.compare(ctx.r5.s64, int64_t(0), ctx.xer);
  ctx.cr1.compare(ctx.f1.f64, ctx.f2.f64);
  const auto va = simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(ctx.v1.u32));
  const auto vb = simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(ctx.v2.u32));
  const auto vc = simde_mm_add_epi32(va, vb);
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(ctx.v3.u32), vc);
  ctx.r3.u64 = ctx.r5.u64;
}

class PpcApp final : public rex::ui::WindowedApp {
 public:
  explicit PpcApp(rex::ui::WindowedAppContext& ctx) : WindowedApp(ctx, "tt-tegra-ppc") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<PpcApp>(ctx);
  }

  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-ppc.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) {
      std::fprintf(stderr, "TT_PPC FAIL opening %s\n", path.c_str());
      return false;
    }
    Report("BEGIN", "0.4.0");
    Report("INFO", "hand-authored ABI fixture; no host codegen or retail PPC");
    Report("BEGIN", "guest-memory");
    memory_ = std::make_unique<rex::memory::Memory>();
    if (!memory_->Initialize()) return Fail("guest-memory-init");
    Report("PASS", "guest-memory-init");
    stack_ = memory_->SystemHeapAlloc(kStackSize, 4096);
    if (!stack_) return Fail("stack-alloc");
    const uint32_t sp = stack_ + kStackSize - 256;
    Report("PASS", "stack-alloc");
    const bool passed = Run(sp);
    if (!passed) return false;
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
      if (stack_) memory_->SystemHeapFree(stack_);
      memory_.reset();
      Report("PASS", "memory-shutdown");
    }
    if (log_) {
      if (success_) Report("PASS", "ppc-abi-probe-complete");
      std::fclose(log_);
      log_ = nullptr;
    }
  }

 private:
  bool Run(uint32_t sp) {
    using rex::runtime::FunctionDispatcher;
    using rex::runtime::ThreadState;
    Report("BEGIN", "function-table");
    FunctionDispatcher dispatcher(memory_.get(), nullptr);
    if (!dispatcher.InitializeFunctionTable(kCode, kCodeSize, kCode, kImageSize, true))
      return Fail("function-table-init");
    table_ = true;
    if (!dispatcher.SetFunction(kCode, &AbiCallee) ||
        !dispatcher.SetFunction(kCode + 4, &ArithmeticCallee))
      return Fail("function-table-register");
    if (dispatcher.GetFunction(kCode) != &AbiCallee ||
        dispatcher.GetFunction(kCode + 4) != &ArithmeticCallee ||
        dispatcher.GetFunction(kCode + 8) != nullptr)
      return Fail("host-function-lookup");
    auto** slots = memory_->TranslateVirtual<PPCFunc**>(kCode + kImageSize);
    if (slots[0] != &AbiCallee || slots[1] != &ArithmeticCallee || slots[2] != nullptr)
      return Fail("guest-function-table");
    Report("PASS", "function-table-and-lookup");

    ThreadState guest(17, sp, 0, memory_.get());
    auto* ctx = guest.context();
    if ((reinterpret_cast<uintptr_t>(ctx) & 63) != 0 || ctx->r1.u64 != sp)
      return Fail("context-alignment");
    if (log_) {
      std::fprintf(log_, "TT_PPC INFO context_size=%zu alignment=%zu\n",
                   sizeof(PPCContext), alignof(PPCContext));
      std::fflush(log_);
    }
    Report("PASS", "context-alignment");
    ctx->lr = kSavedLR;
    ctx->r14.u64 = kNonvolatile;
    auto* prior = ThreadState::Get();
    uint64_t args[9];
    for (size_t i = 0; i < 9; ++i) args[i] = 0x12340000u + i;
    Report("BEGIN", "dispatch-nine-arguments");
    const auto result = dispatcher.Execute(&guest, kCode, args, 9);
    if (log_) {
      std::fprintf(log_, "TT_PPC INFO dispatch-return=%016llx\n",
                   static_cast<unsigned long long>(result));
      std::fflush(log_);
    }
    if (result != kReturn) return Fail("dispatch-nine-arguments");
    if (ctx->r1.u64 != sp || ctx->lr != kSavedLR || ctx->r14.u64 != kNonvolatile ||
        ThreadState::Get() != prior)
      return Fail("dispatcher-restoration");
    Report("PASS", "register-stack-arguments-and-big-endian");
    Report("PASS", "dispatcher-tls-stack-lr-restoration");

    Report("BEGIN", "arithmetic-cr-xer-fpr-simd");
    ctx->f1.f64 = 1.25;
    ctx->f2.f64 = 2.5;
    constexpr uint32_t a[4] = {1, 0xffffffffu, 0x80000000u, 100};
    constexpr uint32_t b[4] = {2, 2, 0x80000000u, 200};
    constexpr uint32_t expected[4] = {3, 1, 0, 300};
    std::memcpy(ctx->v1.u32, a, sizeof(a));
    std::memcpy(ctx->v2.u32, b, sizeof(b));
    uint64_t operands[] = {std::numeric_limits<uint64_t>::max(), 1};
    const auto sum = dispatcher.Execute(&guest, kCode + 4, operands, 2);
    if (sum != 0 || ctx->r5.u64 != 0 || ctx->xer.ca != 1 || ctx->cr0.raw() != 3)
      return Fail("integer-carry-cr");
    Report("PASS", "integer-carry-cr");
    if (ctx->cr1.raw() != 8) return Fail("floating-compare");
    Report("PASS", "floating-compare");
    // Quiet unordered comparison via pinned SDK CR helper.
    ctx->cr1.compare(std::numeric_limits<double>::quiet_NaN(), 0.0);
    if (ctx->cr1.raw() != 1) return Fail("floating-unordered");
    Report("PASS", "floating-unordered");
    if (std::memcmp(ctx->v3.u32, expected, sizeof(expected)) != 0)
      return Fail("simde-lane-add");
    Report("PASS", "simde-lane-add");
    return true;
  }
  bool Fail(const char* stage) {
    success_ = false;
    Report("FAIL", stage);
    return false;
  }
  void Report(const char* state, const char* stage) {
    if (log_) {
      std::fprintf(log_, "TT_PPC %s %s\n", state, stage);
      std::fflush(log_);
    }
    REXLOG_INFO("TT_PPC {} {}", state, stage);
  }
  std::unique_ptr<rex::memory::Memory> memory_;
  std::FILE* log_ = nullptr;
  uint32_t stack_ = 0;
  bool table_ = false;
  bool success_ = false;
};
}  // namespace

REX_DEFINE_APP(tt_tegra_ppc, PpcApp::Create)
