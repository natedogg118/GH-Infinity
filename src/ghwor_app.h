// ghwor - the app: the SDK's lifecycle hooks (rex::app::TitleApp, docs/site/pages/app/app-lifecycle.md in the SDK).

#pragma once

#include <rex/app/title_app.h>
#include <rex/filesystem/mount.h>
#include <rex/kernel/title_runtime.h>
#include <rex/kernel/title_exit.h>
#include <rex/logging/log_category.h>
#include <rex/module.h>
#include <rex/platform/file.h>
#include <rex/settings_registry.h>
#include <rex/ui/style.h>
#include <rex/ui/ui_system.h>
#include <rex/utility.h>

#include <native_x_renderer/native_x_renderer.h>

#include "discord.h"
#include "phone_page.h"
#include "streamer.h"
#include "generated/default/ghwor_init.h"

#include "achievements_mirror.h"
#include "broken_songs.h"
#include "clonehero_songs.h"
#ifdef __PROSPERO__
#include "ps5/guitar/guitar_driver.h"
#include "ps5/controls_screen.h"
#include "ps5/import_screen.h"
#include "ps5/guitar/guitar_screen.h"
#include "ps5/problem_watch.h"
#include "ps5/report_screen.h"
#include "ps5/ps5_keyboard.h"
#include "ps5/ps5_profile_log.h"
#if REX_PLATFORM_PS5
#include "player_data.h"
#include "ps5/last_run.h"
#endif
#endif
#include "keyboard.h"
#include "native_x_renderer_ghwor.h"
#include "ingame_menu.h"
#include "options.h"
#include "player_slots.h"
#include "problem_notes.h"
#include "project.h"
#include "performance_panel.h"
#include "quit_prompt.h"
#include "game_setup.h"
#include "setup_screen.h"
#include "settings_menu.h"
#include "settings.h"
#include "startup.h"
#include "widescreen.h"

class GhworApp : public rex::app::TitleApp {
 public:
  GhworApp() : TitleApp("ghwor", kPPCImageConfig) {}

 protected:
  // Before the SDK reads the command line, ghwor.toml and the environment: the game's settings (and their names before
  // SDK 0.13), NativeXRenderer's and this game's profile for it, the settings this game needs on the title layer
  // (src/startup.cpp), and GH Warriors of Rock Launcher's options (separate executable, launcher/: ghwor_options.toml)
  // over ghwor.toml.
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    REX_TRY_VOID(rex::app::TitleApp::OnConfigure(settings));
    REX_TRY_VOID(ghwor::RegisterSettings(settings));
    // NativeXRenderer's settings (native_x_renderer.*, their old names as aliases) and this game's profile for it
    // (src/native_x_renderer_ghwor.cpp).
    REX_TRY_VOID(native_x_renderer::RegisterSettings(settings));
    native_x_renderer::SetProfile(ghwor::NativeXRendererProfile());
    REX_TRY_VOID(ghwor::SetDefaults(settings));
    ghwor::LoadLauncherOptions(settings, ghwor::OptionsPath());
    return rex::Ok();
  }

  // NativeXRenderer's graphics driver (gpu.driver = native), served by a module of this executable.
  void OnRegisterModules(std::vector<rex::IModule*>& modules) override {
    rex::app::TitleApp::OnRegisterModules(modules);
    native_x_renderer::RegisterModules(modules);
#ifdef __PROSPERO__
    modules.push_back(ghwor::ps5::GuitarModule());  // hid.drivers has it (src/startup.cpp)
#endif
  }

  // Every source read, the drivers not chosen yet: the settings that follow from others (src/options.cpp) and the mod
  // packs the launcher switched on (src/startup.cpp), before the game data is mounted. With one of NativeXRenderer's
  // tool modes asked for (the launcher's "Compiling shaders", the developers' pipeline list), no window, sound,
  // controller or GPU: OnInit runs it instead of the game.
  rex::AppSysRequirements GetRequirements() const override {
    ghwor::ApplyDerivedOptions(REX_SETTINGS());
    if (native_x_renderer::ToolModeRequested()) {
      for (const char* driver : {"ui.driver", "apu.driver", "gpu.driver"}) {
        static_cast<void>(REX_SETTINGS().SetText(rex::SettingLayer::kLock, driver, "none"));
      }
      static_cast<void>(REX_SETTINGS().SetText(rex::SettingLayer::kLock, "hid.drivers", "none"));
      return {};
    }
#if REX_PLATFORM_PS5
    // The player's data are not where they should be: nothing of them is touched (OnInit says it on the TV).
    if (!ghwor::player_data::Current().stopped.empty()) return rex::app::TitleApp::GetRequirements();
#endif
    ghwor::phone_page::ApplyImports();
    ghwor::ConfigureModPacks(REX_SETTINGS(), ghwor::SettingValue<std::filesystem::path>("app.user_root", {}));
    return rex::app::TitleApp::GetRequirements();
  }

#if REX_PLATFORM_PS5
  // What the run before this one left in its notes, if it did not end by its own exit.
  static void LogLastRun() {
    using End = ghwor::ps5::LastRun::End;
    const ghwor::ps5::LastRun last = ghwor::ps5::ReadLastRun();
    switch (last.end) {
      case End::kUnknown:
        REXLOG_INFO("[last run] no notes of it");
        return;
      case End::kExit:
        REXLOG_INFO("[last run] ended by its own exit");
        return;
      case End::kCrash:
        REXLOG_WARN("[last run] crashed:");
        break;
      case End::kNothing:
        REXLOG_WARN("[last run] left no exit and no crash: closed from outside (the PS5's menu, PS5Upload) or killed. Its last notes:");
        break;
    }
    for (const std::string& line : last.lines) {
      REXLOG_WARN("[last run]   {}", line);
    }
  }
#endif

#if REX_PLATFORM_PS5
  // The first start: no game files yet. They come from the player's disc image, then the program starts again. Nothing of
  // the game is loaded, so this has the window for itself. Also when a new version brings new menus.
  static ghwor::game_setup::Places SetupPlaces(const std::filesystem::path& game_root) {
    ghwor::game_setup::Places places{game_root, ghwor::player_data::Folder() / "import", "/app0/menus.patch",
                                     ghwor::SettingValue<std::filesystem::path>("app.user_root", {}) / "Mods", {}};
    for (int i = 0; i < 8; ++i) places.drives.push_back("/mnt/usb" + std::to_string(i));
    return places;
  }
  void RunStopped(const std::string& why) {
    const std::unique_ptr<rex::ui::IDialog> screen =
        ghwor::setup_screen::CreateStopped(GetUI(), GetInput(), why, [] { rex::app::RequestShutdown(0); });
    const auto shown = GetUI().AddDialog(*screen);
    while (RunFrame()) {}
    if (!rex::app::IsShutdownRequested()) rex::app::RequestShutdown(0);
  }
  void RunSetup(const ghwor::game_setup::Places& places) {
    REXLOG_INFO("[setup] files or menus missing in {}", places.assets.string());
    ghwor::game_setup::Start(places, [](const std::string& line) { REXLOG_INFO("{}", line); });
    const std::unique_ptr<rex::ui::IDialog> screen = ghwor::setup_screen::CreateDialog(GetUI(), GetInput(),
        ghwor::player_data::Current().outside ? places.import.string() : "import, where this app is installed");
    {
      const auto shown = GetUI().AddDialog(*screen);
      while (RunFrame()) {}
    }
    ghwor::game_setup::Stop();
    if (!rex::app::IsShutdownRequested()) rex::app::RequestShutdown(0);
  }
#endif

  // The systems run and the window is open; the game is not loaded yet.
  rex::Result<void> OnInit() override {
    REX_TRY_VOID(rex::app::TitleApp::OnInit());
    const std::filesystem::path game_root = ghwor::SettingValue<std::filesystem::path>("title.game_root", {});
    REXLOG_INFO("[startup] {}", native_x_renderer::Describe());
    if (native_x_renderer::ToolModeRequested()) {
      const int code = native_x_renderer::RunToolMode(
          ghwor::NativeXRendererProfile(), game_root,
          ghwor::SettingValue<std::filesystem::path>("app.cache_root", {}));
      rex::app::RequestShutdown(code);
      return rex::Ok();
    }
    REXLOG_INFO("[startup] Started {}", ghwor::ModeText());
    REXLOG_INFO("[startup] Game files: {}", game_root.string());
    const std::filesystem::path user_root = ghwor::SettingValue<std::filesystem::path>("app.user_root", {});
    REXLOG_INFO("[startup] User data: {}", user_root.string());
#if REX_PLATFORM_PS5
    LogLastRun();
    for (const std::string& line : ghwor::player_data::Current().log) REXLOG_INFO("[player data] {}", line);
    if (const std::string& why = ghwor::player_data::Current().stopped; !why.empty()) {
      REXLOG_ERROR("[player data] the game does not start: {}", why);
      RunStopped(why);
      return rex::Ok();
    }
    ghwor::problem_watch::Start(GetInput());
    if (const std::unique_ptr<rex::ui::IDialog> question = ghwor::report_screen::AtStart(GetUI(), GetInput())) {
      const auto shown = GetUI().AddDialog(*question);
      while (ghwor::report_screen::Shown() && RunFrame()) {}
      if (rex::app::IsShutdownRequested()) return rex::Ok();
    }
#endif
#if REX_PLATFORM_PS5
    if (const auto places = SetupPlaces(game_root); ghwor::game_setup::Needed(places)) {
      RunSetup(places);
      return rex::Ok();
    }
#endif
    // The launchers' profile: its saves, its name (src/startup.cpp).
    ghwor::ConfigureProfile(user_root);
    if (!ghwor::CheckGameFiles(game_root)) {
      // Quit without the SDK's own error box (CheckGameFiles showed one): LaunchTitle then loads nothing.
      rex::app::RequestShutdown(1);
      return rex::Ok();
    }
    // B on the title screen asks whether to quit (src/quit_prompt.cpp).
    ghwor::RegisterQuitPrompt(GetUI());
    // BACK in a song's pause opens the note highway's menu; what it changes goes into the launcher's options file
    // (src/ingame_menu.cpp). The SDK's dialogs in this game's accent (the launcher's palette).
    GetUI().GetStyle().dialog.accent = rex::ui::Color::FromRGB8(0xF26B3A);
    ghwor::ingame_menu::Register(GetUI(), ghwor::OptionsPath());
    // The launcher's settings in the game: START + BACK held, F1, Options (src/settings_menu.cpp).
    ghwor::settings_menu::Register(GetUI());
    // The other players join at the bottom of the main menu (src/player_slots.cpp).
    ghwor::player_slots::Register(GetUI());
    // The keyboard as a guitar and the controllers' layouts, before the guest starts: the hooks ask the input system
    // (src/keyboard.cpp, src/controller_layout.cpp, src/players.cpp).
    ghwor::InitializeKeyboard(GetInput());
#ifdef __PROSPERO__
    ghwor::ps5::StartKeyboard();
    ghwor::guitar_screen::Register(GetUI(), GetInput());  // the guitar check
    ghwor::controls_screen::Register(GetUI(), GetInput());
    ghwor::import_screen::Register(GetUI(), GetInput());
    ghwor::report_screen::Register(GetUI(), GetInput());
    ghwor::ps5::StartProfileLog();
#endif
    // Ultrawide's black bars outside a song (src/widescreen.cpp), a dialog of the SDK's ImGui layer for the whole
    // session; it also gives the cameras the output's size as it draws.
    menu_bars_ = ghwor::CreateMenuBars();
    menu_bars_guard_ = GetUI().AddDialog(*menu_bars_);
    // The start screen's panel (src/performance_panel.cpp).
    mode_panel_ = ghwor::performance_panel::CreateDialog();
    mode_panel_guard_ = GetUI().AddDialog(*mode_panel_);
    return rex::Ok();
  }

  // Before the title loads: the Clone Hero library's files (src/clonehero_songs.cpp), a tree of ours laid over game:
  // under the mod packs (title.game_overlays) and the player's overlay folder (title.game_vfs_overlay). The game itself
  // is title.game_root, as without it.
  rex::Result<std::shared_ptr<rex::filesystem::IFileSystemProvider>> CreateGameSource() override {
    std::vector<rex::filesystem::MountSource> overlays;
    // The saves are copied, or put back, before anything reads them (src/save_backups.cpp).
    ghwor::phone_page::BackUpSaves();
    ghwor::phone_page::BeforeLibrary();
    if (std::shared_ptr<rex::filesystem::IFileSystemProvider> library = clonehero_songs::CreateProvider()) {
      overlays.push_back({{}, std::move(library)});
    }
    if (rex::Result<void> set = GetTitleRuntime().SetVFSOverlays(std::move(overlays)); !set) {
      REXLOG_WARN("[clone hero] the library's files not laid over game: {}", set.error().GetDescription());
    }
    return rex::app::TitleApp::CreateGameSource();
  }

  // The title loaded (its achievement unlocks too), the guest not started: the profile's unlocks copied where
  // RecompLauncher looks for them, and again at each unlock (src/achievements_mirror.cpp).
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    REX_TRY_VOID(rex::app::TitleApp::OnTitleLaunch(title));
    ghwor::achievements_mirror::Watch(title);
#if REX_PLATFORM_PS5
    ghwor::problem_watch::Watch();
#endif
    ghwor::phone_page::Start();  // the page for a phone (src/phone_page.cpp)
    ghwor::streamer::Start();  // the streamer mode's file emptied (src/streamer.cpp)
    ghwor::discord::Start();   // the song playing on the Discord profile (src/discord.cpp)
    ghwor::broken_songs::Start();  // the songs that did not load (src/broken_songs.cpp)
    return rex::Ok();
  }

  // The game ended on its own (the SDK then asks whether to restart it or quit).
  void OnTitleExit(rex::kernel::TitleExitReason reason) override {
    ghwor::achievements_mirror::Stop();
    ghwor::discord::Stop();
    REXLOG_INFO("[ghwor] Title exited: {}", rex::kernel::GetTitleExitReasonName(reason));
    ghwor::broken_songs::Stop(reason == rex::kernel::TitleExitReason::kBugCheck);
    if (reason == rex::kernel::TitleExitReason::kBugCheck) ghwor::problem_notes::Tell(ghwor::problem_notes::Problem::kGameStopped);
    rex::app::TitleApp::OnTitleExit(reason);
  }

  void OnShutdown() override {
    ghwor::broken_songs::Stop(false);
    ghwor::discord::Stop();
    ghwor::achievements_mirror::Stop();
    menu_bars_guard_ = {};
    menu_bars_.reset();
    mode_panel_guard_ = {};
    mode_panel_.reset();
    rex::app::TitleApp::OnShutdown();
  }

 private:
  std::unique_ptr<rex::ui::IDialog> menu_bars_;
  rex::ScopeGuard menu_bars_guard_;
  std::unique_ptr<rex::ui::IDialog> mode_panel_;
  rex::ScopeGuard mode_panel_guard_;
};
