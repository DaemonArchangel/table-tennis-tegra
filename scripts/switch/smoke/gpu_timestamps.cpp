// SPDX-License-Identifier: MIT
// 008B independent timestamp contract: synthetic buffer fills, no guest data.
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <rex/system/gpu_plugin.h>
#include <rex/ui/vulkan/presenter.h>
#include <rex/ui/vulkan/util.h>
#include <rex/ui/windowed_app.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
class TimestampApp final : public rex::ui::WindowedApp {
 public:
  explicit TimestampApp(rex::ui::WindowedAppContext& ctx)
      : WindowedApp(ctx, "tt-tegra-gpu-timestamps") {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::make_unique<TimestampApp>(ctx);
  }
  bool OnInitialize() override {
    const std::string path = std::string(RexSwitchLogDir()) + "tt-gpu-timestamps.log";
    log_ = std::fopen(path.c_str(), "w");
    if (!log_) return false;
    graphics_ = rex::system::LoadGpuPlugin("xenos", "vulkan");
    if (!graphics_ || graphics_->SetupPresentation(&app_context()) != 0 ||
        !graphics_->has_presentation() || !graphics_->presenter()) {
      Report("FAIL", "setup");
      return false;
    }
    auto* presenter = static_cast<rex::ui::vulkan::VulkanPresenter*>(graphics_->presenter());
    dev_ = presenter->vulkan_device();
    const bool pass = Run();
    Report(pass ? "PASS" : "FAIL", "timestamp-probe-complete");
    app_context().RequestDeferredQuit();
    return true;
  }

 protected:
  void OnDestroy() override {
    // A timed-out submission may still own these resources. Never free or
    // recycle them before completion; retain them until process teardown.
    if (dev_ && !pending_) {
      const auto& d = dev_->functions();
      const auto device = dev_->device();
      if (fence_) d.vkDestroyFence(device, fence_, nullptr);
      if (pool_) d.vkDestroyCommandPool(device, pool_, nullptr);
      if (query_) d.vkDestroyQueryPool(device, query_, nullptr);
      if (buffer_) d.vkDestroyBuffer(device, buffer_, nullptr);
      if (memory_) d.vkFreeMemory(device, memory_, nullptr);
    }
    if (graphics_) {
      graphics_->Shutdown();
      graphics_.reset();
    }
    if (log_) std::fclose(log_);
  }

 private:
  void Report(const char* level, const char* message) {
    std::fprintf(log_, "TT_GPU_TIMESTAMPS %s %s\n", level, message);
    std::fflush(log_);
  }
  bool Check(VkResult result, const char* stage) {
    if (result == VK_SUCCESS) return true;
    std::fprintf(log_, "TT_GPU_TIMESTAMPS FAIL %s result=%d\n", stage, int(result));
    std::fflush(log_);
    return false;
  }
  bool Run() {
    const auto& d = dev_->functions();
    const auto& i = dev_->vulkan_instance()->functions();
    const VkDevice device = dev_->device();
    const uint32_t family = dev_->queue_family_graphics_compute();
    VkPhysicalDeviceProperties props{};
    i.vkGetPhysicalDeviceProperties(dev_->physical_device(), &props);
    uint32_t count = 0;
    i.vkGetPhysicalDeviceQueueFamilyProperties(dev_->physical_device(), &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    if (count) i.vkGetPhysicalDeviceQueueFamilyProperties(dev_->physical_device(), &count, families.data());
    const uint32_t bits = family < count ? families[family].timestampValidBits : 0;
    const double period = props.limits.timestampPeriod;
    auto write = reinterpret_cast<PFN_vkCmdWriteTimestamp>(i.vkGetDeviceProcAddr(device, "vkCmdWriteTimestamp"));
    auto read = reinterpret_cast<PFN_vkGetQueryPoolResults>(i.vkGetDeviceProcAddr(device, "vkGetQueryPoolResults"));
    auto fill = reinterpret_cast<PFN_vkCmdFillBuffer>(i.vkGetDeviceProcAddr(device, "vkCmdFillBuffer"));
    std::fprintf(log_, "TT_GPU_TIMESTAMPS INFO family=%u bits=%u period_ns=%.9g entrypoints=%d\n",
                 family, bits, period, int(write && read && fill));
    std::fflush(log_);
    if (!bits || bits > 64 || !std::isfinite(period) || period <= 0 || !write || !read || !fill) {
      Report("UNSUPPORTED", "timestamp-capability");
      return false;
    }
    VkQueryPoolCreateInfo qi{};
    qi.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qi.queryCount = 2;
    if (!Check(d.vkCreateQueryPool(device, &qi, nullptr, &query_), "create-query")) return false;
    VkCommandPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pi.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pi.queueFamilyIndex = family;
    if (!Check(d.vkCreateCommandPool(device, &pi, nullptr, &pool_), "create-command-pool")) return false;
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = pool_;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd{};
    if (!Check(d.vkAllocateCommandBuffers(device, &ai, &cmd), "allocate-command")) return false;
    VkFenceCreateInfo fi{};
    fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (!Check(d.vkCreateFence(device, &fi, nullptr, &fence_), "create-fence")) return false;
    constexpr VkDeviceSize max_bytes = 16 * 1024 * 1024;
    if (!rex::ui::vulkan::util::CreateDedicatedAllocationBuffer(dev_, max_bytes,
          VK_BUFFER_USAGE_TRANSFER_DST_BIT, rex::ui::vulkan::util::MemoryPurpose::kDeviceLocal,
          buffer_, memory_)) {
      Report("FAIL", "allocate-fill-buffer");
      return false;
    }

    // Alternate empty and two fill sizes, repeat query reset and fence reuse.
    // GPU span includes synchronization and scheduling; it is not bandwidth.
    unsigned nonzero = 0;
    for (unsigned n = 0; n < 12; ++n) {
      const VkDeviceSize bytes = n % 3 == 0 ? 0 : n % 3 == 1 ? 1024 * 1024 : max_bytes;
      if (!Check(d.vkResetCommandPool(device, pool_, 0), "reset-command-pool") ||
          !Check(d.vkResetFences(device, 1, &fence_), "reset-fence")) return false;
      VkCommandBufferBeginInfo bi{};
      bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
      bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
      if (!Check(d.vkBeginCommandBuffer(cmd, &bi), "begin")) return false;
      d.vkCmdResetQueryPool(cmd, query_, 0, 2);
      write(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, query_, 0);
      if (bytes) fill(cmd, buffer_, 0, bytes, n);
      write(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, query_, 1);
      if (!Check(d.vkEndCommandBuffer(cmd), "end")) return false;
      VkSubmitInfo si{};
      si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
      si.commandBufferCount = 1;
      si.pCommandBuffers = &cmd;
      const auto start = std::chrono::steady_clock::now();
      {
        auto queue = dev_->AcquireQueue(family, 0);
        if (!Check(d.vkQueueSubmit(queue.queue(), 1, &si, fence_), "submit")) return false;
      }
      pending_ = true;
      if (!Check(d.vkWaitForFences(device, 1, &fence_, VK_TRUE, 5000000000ULL), "retire")) return false;
      pending_ = false;
      const double wall_ns = std::chrono::duration<double, std::nano>(
          std::chrono::steady_clock::now() - start).count();
      uint64_t data[4]{};
      // Read only after the fence, with availability and without WAIT_BIT.
      if (!Check(read(device, query_, 0, 2, sizeof(data), data, 2 * sizeof(uint64_t),
                      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT), "read")) return false;
      if (!data[1] || !data[3]) {
        Report("FAIL", "retired-query-unavailable");
        return false;
      }
      uint64_t delta = data[2] - data[0];
      if (bits < 64) delta &= (uint64_t(1) << bits) - 1;
      const double span_ns = double(delta) * period;
      if (bytes && delta) ++nonzero;
      std::fprintf(log_, "TT_GPU_TIMESTAMPS SAMPLE n=%u bytes=%llu begin=%llu end=%llu delta=%llu span_ns=%.3f cpu_wall_ns=%.3f\n",
          n, static_cast<unsigned long long>(bytes), static_cast<unsigned long long>(data[0]),
          static_cast<unsigned long long>(data[2]), static_cast<unsigned long long>(delta),
          span_ns, wall_ns);
      std::fflush(log_);
      if (!std::isfinite(span_ns) || span_ns > 60000000000.0) {
        Report("FAIL", "implausible-timestamp-span");
        return false;
      }
    }
    if (!nonzero) {
      Report("FAIL", "all-filled-timestamps-zero");
      return false;
    }
    Report("PASS", "query-retirement-and-reuse");
    return true;
  }

  std::FILE* log_ = nullptr;
  std::unique_ptr<rex::system::IGraphicsSystem> graphics_;
  const rex::ui::vulkan::VulkanDevice* dev_ = nullptr;
  VkQueryPool query_ = VK_NULL_HANDLE;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  VkFence fence_ = VK_NULL_HANDLE;
  VkBuffer buffer_ = VK_NULL_HANDLE;
  VkDeviceMemory memory_ = VK_NULL_HANDLE;
  bool pending_ = false;
};
}  // namespace
REX_DEFINE_APP(tt_tegra_gpu_timestamps, TimestampApp::Create)
