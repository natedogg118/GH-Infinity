// See performance_panel.h.
#include "performance_panel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <rex/app/title_app.h>
#include <rex/logging/log_category.h>
#include <rex/kernel/title_runtime.h>

#include "guest_qb.h"
#include "ingame_menu.h"
#include "settings.h"

// Static: the SDK has its own copy, which it does not share.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb/stb_image.h>

namespace ghwor::performance_panel {
namespace {

using namespace guest_qb;

std::atomic<bool> g_show{false};
std::atomic<bool> g_restart{false};

int FrameRate() { return GetSettings().frame_rate.Get() == 60 ? 60 : 120; }
int OtherRate() { return FrameRate() == 60 ? 120 : 60; }

uint32_t Node(const uint8_t* base) {
  static const uint32_t kPanel = QbKey("ghwor_mode_panel");
  return base ? GlobalNode(base, kPanel) : 0;
}

// The picture of the mode that is on: panel-120.png or panel-60.png of the menus' mod pack (the player's own, not in this
// repository). Without it only the background and the button hints show. burn-120.png and burn-60.png are the flames of
// the active mode: kBurnCount pictures of the panel's part at kBurnX, kBurnY, in rows of kBurnColumns.
class PanelDialog final : public rex::ui::DialogBase {
 public:
  bool NeedsContinuousPaint() const override { return g_show.load(std::memory_order_relaxed) || shown_; }

  bool Draw(ImGuiIO& io) override {
    // Loaded before it is wanted: the first picture must not wait for the file.
    if (!Load()) return true;
    const auto now = std::chrono::steady_clock::now();
    const bool wanted = g_show.load(std::memory_order_relaxed);
    if (wanted) {
      shown_ = true;
      last_ = now;
    } else if (!shown_ || now - last_ > kStay) {
      shown_ = false;
      return true;
    }
    // The game's 1920 x 1080 in the middle of the window. The picture covers its own panel (175..828, 207..883).
    constexpr float kMiddleX = 501.0f, kMiddleY = 545.0f, kHeight = 720.0f;
    const float scale = std::min(io.DisplaySize.x / 1920.0f, io.DisplaySize.y / 1080.0f);
    const float left = (io.DisplaySize.x - 1920.0f * scale) * 0.5f, top = (io.DisplaySize.y - 1080.0f * scale) * 0.5f;
    const float high = kHeight * scale, wide = high * float(texture_->Width) / float(texture_->Height);
    const ImVec2 middle(left + kMiddleX * scale, top + kMiddleY * scale);
    // Solid from its first frame: the game's own panel below is never seen.
    ImGui::GetBackgroundDrawList()->AddImage(
        texture_->GetTexRef(), ImVec2(middle.x - wide * 0.5f, middle.y - high * 0.5f),
        ImVec2(middle.x + wide * 0.5f, middle.y + high * 0.5f), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE);
    if (burn_) DrawBurn(now, ImVec2(middle.x - wide * 0.5f, middle.y - high * 0.5f), high / float(texture_->Height));
    return true;
  }

 private:
  static constexpr int kBurnX = 290, kBurnY = 150, kBurnWide = 362, kBurnHigh = 200, kBurnColumns = 10, kBurnCount = 80;
  static constexpr double kBurnRate = 40.0;

  void DrawBurn(std::chrono::steady_clock::time_point now, ImVec2 corner, float scale) {
    const double at = std::fmod(std::chrono::duration<double>(now.time_since_epoch()).count() * kBurnRate, kBurnCount);
    const int first = std::min(int(at), kBurnCount - 1);
    // Two pictures mixed: 40 pictures a second look smooth at 120 FPS. One pixel in from each edge: no neighbour shows.
    const auto draw = [&](int n, int alpha) {
      const float x = float(n % kBurnColumns * kBurnWide + 1), y = float(n / kBurnColumns * kBurnHigh + 1);
      const float wide = float(kBurnWide - 2), high = float(kBurnHigh - 2);
      const ImVec2 at0(corner.x + float(kBurnX + 1) * scale, corner.y + float(kBurnY + 1) * scale);
      ImGui::GetBackgroundDrawList()->AddImage(
          burn_->GetTexRef(), at0, ImVec2(at0.x + wide * scale, at0.y + high * scale),
          ImVec2(x / float(burn_->Width), y / float(burn_->Height)),
          ImVec2((x + wide) / float(burn_->Width), (y + high) / float(burn_->Height)), IM_COL32(255, 255, 255, alpha));
    };
    draw(first, 255);
    draw((first + 1) % kBurnCount, int((at - first) * 255.0));
  }

  bool Load() {
    if (tried_) return texture_ != nullptr;
    tried_ = true;
    texture_ = LoadPicture("panel-");
    if (texture_) burn_ = LoadPicture("burn-");
    if (burn_ && (burn_->Width != kBurnWide * kBurnColumns || burn_->Height != kBurnHigh * (kBurnCount / kBurnColumns))) {
      REXLOG_WARN("[start screen] the flames' picture has the wrong size: not used");
      burn_ = nullptr;
    }
    return texture_ != nullptr;
  }

  static ImTextureData* LoadPicture(const char* name) {
    return performance_panel::LoadPicture(SettingValue<std::filesystem::path>("app.user_root", {}) / "Mods" / "new-menus" /
                                          (name + std::to_string(FrameRate()) + ".png"));
  }

  // Never freed: the UI's drawing keeps the address until its own end.
  ImTextureData* texture_ = nullptr;
  ImTextureData* burn_ = nullptr;
  // Stays this long after the screen ends: the game's last frames with its own panel are still on their way to the TV.
  static constexpr std::chrono::milliseconds kStay{60};
  std::chrono::steady_clock::time_point last_;
  bool shown_ = false, tried_ = false;
};

}  // namespace

ImTextureData* LoadPicture(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  int width = 0, height = 0, channels = 0;
  stbi_uc* pixels = bytes.empty() ? nullptr
                                  : stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                                                          int(bytes.size()), &width, &height, &channels, 4);
  if (!pixels) {
    REXLOG_WARN("[start screen] no picture {}", path.string());
    return nullptr;
  }
  auto* texture = new ImTextureData;
  texture->Create(ImTextureFormat_RGBA32, width, height);
  std::memcpy(texture->GetPixels(), pixels, size_t(width) * size_t(height) * 4);
  texture->UseColors = true;
  ImGui::RegisterUserTexture(texture);
  stbi_image_free(pixels);
  REXLOG_INFO("[start screen] {}, {} x {}", path.filename().string(), width, height);
  return texture;
}

std::unique_ptr<rex::ui::IDialog> CreateDialog() { return std::make_unique<PanelDialog>(); }

uint32_t GlobalsBytes() { return 2 * 20 + 2 * 32; }

void SetGlobals(uint8_t* base, Arena& arena) {
  const bool ok = SetGlobal(base, arena, QbKey("ghwor_mode_panel"), kTypeInteger, 0) &&
                  SetGlobal(base, arena, QbKey("ghwor_t_mode_change"), kTypeWideString,
                            GuestWideString(base, arena, "SWITCH TO " + std::to_string(OtherRate()) + " FPS"));
  if (!ok) REXLOG_WARN("[start screen] the scripts' globals not made");
}

void OnMainFrame() {
  uint8_t* base = GuestBase();
  const uint32_t node = Node(base);
  const uint32_t state = node ? L32(base, node + 12) : 0;
  g_show.store(state != 0, std::memory_order_relaxed);
  if (state != 2 || g_restart.load(std::memory_order_relaxed)) return;
  const int rate = OtherRate();
  REXLOG_INFO("[start screen] {} FPS chosen: the game starts again", rate);
  ingame_menu::SaveOptions({{"ghwor_frame_rate", std::to_string(rate)}});
  Restart();
}

void Restart() {
  if (g_restart.exchange(true)) return;
  rex::app::RequestShutdown(0);
}

bool Restarting() { return g_restart.load(); }

}  // namespace ghwor::performance_panel
