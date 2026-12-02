// SPDX-License-Identifier: MIT
// First retail integration host: stock SDK presentation, input, audio and kernel.
// No desktop generated-code patches, no native renderer and no clock overrides.
#if defined(TT_HOST_CONTRACT_ONLY)
#include <rex/image_info.h>
extern const rex::PPCImageInfo PPCImageConfig;
#else
#include "tabletennis_init.h"
#endif

#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>

namespace {
class TableTennisHorizonApp final : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<TableTennisHorizonApp>(
        new TableTennisHorizonApp(ctx, "tabletennis", PPCImageConfig));
  }

 protected:
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto root = rex::filesystem::GetExecutableFolder();
    paths.game_data_root = root / "game_root";
    paths.user_data_root = root / "user_data";
    paths.cache_root = root / "cache";
    paths.update_data_root.clear();
    paths.metadata_root.clear();
    paths.config_path = root / "tabletennis.toml";
  }
  void OnPostInitLogging() override {
    REXLOG_INFO("TT_BOOT stage=environment");
  }
  void OnPreSetup(rex::RuntimeConfig& config) override {
    config.gpu_plugin = "xenos";
    REXLOG_INFO("TT_BOOT stage=pre-setup");
  }
  void OnPostLoadXexImage() override {
    REXLOG_INFO("TT_BOOT stage=xex-loaded");
  }
  void OnPostSetup() override {
    REXLOG_INFO("TT_BOOT stage=runtime-ready");
  }
  void OnPreLaunchModule() override {
    REXLOG_INFO("TT_BOOT stage=pre-launch");
  }
  void OnPostLaunchModule(rex::system::XThread*) override {
    REXLOG_INFO("TT_BOOT stage=guest-thread-created");
  }
  void OnGuestThreadExit(rex::system::XThread*) override {
    REXLOG_INFO("TT_BOOT stage=guest-thread-exit");
  }
  void OnShutdown() override {
    REXLOG_INFO("TT_BOOT stage=shutdown");
  }
};
}  // namespace

REX_DEFINE_APP(tabletennis, TableTennisHorizonApp::Create)
