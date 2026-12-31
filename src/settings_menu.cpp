// ghwor - the launcher's settings inside the game (ghwor.settings_menu; docs/technical/settings-menu.md).
//
// One menu for what is everyone's (a player's own is in the players' panel, src/player_choices.cpp): the SDK's settings
// menu (rex::ui::GameMenuConfig with sections, over the whole window), opened
// - by START and BACK held together for a second, on any screen. START waits a moment for BACK, since the game acts on it
//   (it pauses, it chooses); BACK waits too but in a song, where it is Star Power. In a song the game is paused first, by
//   its own START; nothing opens in one that cannot pause (online with others, a cutscene).
// - by F1, and by our item in the game's Options (ghwor_open_settings, src/imported_scripts.cpp).
//
// The rows are the launcher's: its tables of switches and choices (launcher/game.h), with its own texts in the five
// languages (launcher/game.cpp and the launcher's texts.cpp, compiled into the game too). A change is written into the
// launcher's options file when the menu closes, under the launcher's names. What the game reads again takes it at once
// (kNow) or in the next song (kNextSong); what it reads once as it starts is only written (kRestart), its setting left
// alone: a renderer half on the new value is worse than one on the old. Sound and Cheats are the game's own values, kept
// in its save (below).

#include "settings_menu.h"

#include "custom_settings.h"
#include "guest_qb.h"
#include "ingame_menu.h"
#include "lyrics.h"
#include "player_choices.h"
#include "players.h"
#include "settings.h"
#include "settings_table.h"
#include "song_buttons.h"
#include "startup.h"
#include "web_settings.h"
#include "widescreen.h"
#ifdef __PROSPERO__
#include "ps5/controls_screen.h"
#include "ps5/import_screen.h"
#include "ps5/report_screen.h"
#include "problem_notes.h"
#include "ps5/guitar/guitar_screen.h"
#endif

#include "game.h"   // launcher/
#include "texts.h"  // recomp_launcher/src/core/

#include <native_x_renderer/native_x_renderer.h>
#include <rex/hid/pad.h>
#include <rex/input_keys.h>
#include <rex/logging/log_category.h>
#include <rex/settings_registry.h>
#include <rex/ui/game_menu.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/ui_system.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A PS5's names of the buttons, as in the game menu.
#ifdef __PROSPERO__
#define PAD_START "OPTIONS"
#define PAD_BACK "TOUCH PAD"
#define PAD_OWN "TRIANGLE"  // opens the highway's menu and a player's panel: every controller has it
#else
#define PAD_START "START"
#define PAD_BACK "BACK"
#define PAD_OWN "BACK"
#endif

namespace ghwor::settings_menu {

namespace {

namespace game = launcher::game;
using Row = rex::ui::GameMenuRow;
using Section = rex::ui::GameMenuSection;
using ingame_menu::Highway;

std::atomic<rex::ui::IUISystem*> g_ui{nullptr};

// --- The game's state, from guest memory only (the input thread asks with its lock held).

int32_t GetInt(const std::string& name) {
  const uint8_t* base = guest_qb::GuestBase();
  const uint32_t node = base ? guest_qb::GlobalNode(base, guest_qb::QbKey(name)) : 0;
  return node ? int32_t(guest_qb::L32(base, node + 12)) : 0;
}

void SetInt(const std::string& name, uint32_t value) {
  uint8_t* base = guest_qb::GuestBase();
  if (const uint32_t node = base ? guest_qb::GlobalNode(base, guest_qb::QbKey(name)) : 0) {
    guest_qb::S32(base, node + 12, value);
  }
}

// From a song's start to its end, the pause included.
bool InSong() { return GetInt("playing_song") == 1; }

// Party Play: its songs go on without whoever stops playing, and START there is one player's own menu.
bool PartyPlay() {
  static const uint32_t kFreeplay = guest_qb::QbKey("freeplay");
  return uint32_t(GetInt("game_mode")) == kFreeplay;
}

bool OnlineWithOthers() { return GetInt("is_network_game") != 0 && GetInt("ghwor_cs_local") != 1; }

bool MayOpen() {
  const uint8_t* base = guest_qb::GuestBase();
  // The scripts loaded, and the first press (the profile's, src/players.cpp) made.
  if (!base || !guest_qb::GlobalNode(base, guest_qb::QbKey("ghwor_settings_open")) || !PressWindowDone()) return false;
  return !LoadingShown() && GetInt("is_changing_levels") == 0 && !(InSong() && OnlineWithOthers());
}

bool Ready() { return !InSong() || PartyPlay() || ingame_menu::SongPaused(); }

// The card that tells of the menu, on every screen it opens on but over a song being played: there it is in the pause.
bool Hint() { return MayOpen() && (!InSong() || ingame_menu::SongPaused()); }

uint16_t Withheld() {
  return InSong() && !ingame_menu::SongPaused() ? uint16_t(rex::hid::kPadStart)
                                                : uint16_t(rex::hid::kPadStart | rex::hid::kPadBack);
}

// --- Texts of the menu's own; the rows' are the launcher's.

struct Texts {
  const char* title;
  const char* highway;
  const char* gameplay;
  const char* bands;
  const char* graphics;
  const char* highway_sub;
  const char* own_sub;  // with ghwor.player_slots: where a player's own are
  const char* bands_sub;
  const char* bands_none;
  const char* background;
  const char* shape;
  const char* look;
  const char* effects;
  const char* hit_window;
  const char* notes;
  const char* lyrics;
  const char* screen_effects;
  const char* image;
  const char* now;
  const char* next_song;
  const char* restart;
  const char* item_help;  // Options'
};

const Texts& TextsFor(uint32_t language) {
  static const Texts kEnglish = {
      "Settings", "Highway", "Gameplay", "Songs' bands", "Graphics",
      "In a song's pause, " PAD_OWN " opens these with the highway in view.",
      "For everyone. Each player can choose their own hit window and picture in their panel: " PAD_OWN " held on the main menu.",
      "The bands and guests of the songs of other Guitar Hero games, from the characters you imported.",
      "Nothing here yet: import another Guitar Hero game's characters in the launcher.",
      "BACKGROUND", "SHAPE", "LOOK", "NOTE EFFECTS", "HIT WINDOW", "NOTES", "LYRICS", "SCREEN EFFECTS", "IMAGE",
      "Applies at once", "From the next song", "The next time you open the game",
      "THE LAUNCHER'S SETTINGS. ANYWHERE: HOLD " PAD_START " + " PAD_BACK ""};
  static const Texts kGerman = {
      "Einstellungen", "Highway", "Spielweise", "Bands der Songs", "Grafik",
      "In der Pause eines Songs öffnet " PAD_OWN " diese Werte mit Blick auf den Highway.",
      "Für alle. Jeder Spieler kann sein eigenes Trefferfenster und Bild in seinem Feld wählen: " PAD_OWN " im Hauptmenü halten.",
      "Die Bands und Gäste der Songs anderer Guitar-Hero-Spiele, aus den importierten Charakteren.",
      "Noch nichts: Importiere im Launcher die Charaktere eines anderen Guitar Hero.",
      "HINTERGRUND", "FORM", "AUSSEHEN", "NOTENEFFEKTE", "TREFFERFENSTER", "NOTEN", "SONGTEXT", "BILDEFFEKTE", "BILD",
      "Gilt sofort", "Ab dem nächsten Song", "Beim nächsten Start des Spiels",
      "DIE EINSTELLUNGEN DES LAUNCHERS. ÜBERALL: " PAD_START " + " PAD_BACK " HALTEN"};
  static const Texts kFrench = {
      "Réglages", "Highway", "Jeu", "Groupes des chansons", "Graphismes",
      "Dans la pause d'une chanson, " PAD_OWN " les ouvre avec le highway en vue.",
      "Pour tout le monde. Chaque joueur peut choisir sa fenêtre de frappe et son image dans son panneau : " PAD_OWN " maintenu "
      "dans le menu principal.",
      "Les groupes et les invités des chansons des autres Guitar Hero, parmi les personnages importés.",
      "Rien pour l'instant : importez dans le launcher les personnages d'un autre Guitar Hero.",
      "FOND", "FORME", "ASPECT", "EFFETS DES NOTES", "FENÊTRE DE FRAPPE", "NOTES", "PAROLES", "EFFETS D'ÉCRAN", "IMAGE",
      "S'applique aussitôt", "Dès la prochaine chanson", "Au prochain lancement du jeu",
      "LES RÉGLAGES DU LAUNCHER. PARTOUT : MAINTENIR " PAD_START " + " PAD_BACK ""};
  static const Texts kSpanish = {
      "Ajustes", "Highway", "Jugabilidad", "Bandas de las canciones", "Gráficos",
      "En la pausa de una canción, " PAD_OWN " los abre con el highway a la vista.",
      "Para todos. Cada jugador puede elegir su ventana de golpeo y su fondo en su panel: " PAD_OWN " mantenido en el menú "
      "principal.",
      "Las bandas y los invitados de las canciones de otros Guitar Hero, con los personajes que importaste.",
      "Todavía no hay nada: importa en el launcher los personajes de otro Guitar Hero.",
      "FONDO", "FORMA", "ASPECTO", "EFECTOS DE LAS NOTAS", "VENTANA DE GOLPEO", "NOTAS", "LETRA", "EFECTOS DE PANTALLA",
      "IMAGEN", "Se aplica al momento", "Desde la próxima canción", "La próxima vez que abras el juego",
      "LOS AJUSTES DEL LAUNCHER. EN CUALQUIER SITIO: MANTÉN " PAD_START " + " PAD_BACK ""};
  static const Texts kItalian = {
      "Impostazioni", "Highway", "Gioco", "Band dei brani", "Grafica",
      "Nella pausa di un brano, " PAD_OWN " le apre con l'highway in vista.",
      "Per tutti. Ogni giocatore può scegliere la sua finestra di colpo e il suo sfondo nel suo pannello: " PAD_OWN " tenuto "
      "premuto nel menu principale.",
      "Le band e gli ospiti dei brani degli altri Guitar Hero, dai personaggi importati.",
      "Ancora niente: importa nel launcher i personaggi di un altro Guitar Hero.",
      "SFONDO", "FORMA", "ASPETTO", "EFFETTI DELLE NOTE", "FINESTRA DI COLPO", "NOTE", "TESTO", "EFFETTI SCHERMO",
      "IMMAGINE", "Si applica subito", "Dal prossimo brano", "Alla prossima apertura del gioco",
      "LE IMPOSTAZIONI DEL LAUNCHER. OVUNQUE: TIENI PREMUTI " PAD_START " + " PAD_BACK ""};
  switch (language) {
    case 3:
      return kGerman;
    case 4:
      return kFrench;
    case 5:
      return kSpanish;
    case 6:
      return kItalian;
    default:
      return kEnglish;
  }
}

// --- The launcher's options (the UI thread, while the menu is open).

std::map<std::string, std::string> g_file;     // the options file as the menu opened, each value as text
std::map<std::string, std::string> g_changed;  // what to write, as TOML

enum class When { kNow, kNextSong, kRestart };

// The SDK's name of a launcher option.
std::string SettingName(const std::string& key) {
  constexpr std::string_view kOurs = "ghwor_", kRenderers = "native_x_renderer_";
  if (key.starts_with(kOurs)) return "ghwor." + key.substr(kOurs.size());
  if (key.starts_with(kRenderers)) return "native_x_renderer." + key.substr(kRenderers.size());
  return key;
}

std::string Value(const std::string& key, const std::string& fallback) {
  if (const auto found = g_file.find(key); found != g_file.end()) return found->second;
  if (rex::Result<rex::SettingBase*> setting = REX_SETTINGS().Find(SettingName(key))) return (*setting)->GetText();
  return fallback;
}

void Set(const std::string& key, const std::string& value, bool quoted, When when, void (*apply)()) {
  if (when != When::kRestart) {
    if (rex::Result<void> set = REX_SETTINGS().SetText(SettingName(key), value); !set) {
      REXLOG_WARN("[settings menu] {} not changed: {}", key, set.error().GetDescription());
      return;
    }
  }
  g_file[key] = value;
  g_changed[key] = quoted ? "\"" + value + "\"" : value;
  if (apply) apply();
}

bool SameValue(const std::string& a, const std::string& b) {
  if (a == b) return true;
  if (a.empty() || b.empty()) return false;
  char *end_a = nullptr, *end_b = nullptr;
  const double x = std::strtod(a.c_str(), &end_a), y = std::strtod(b.c_str(), &end_b);
  return !*end_a && !*end_b && x == y;
}

Row Group(const char* label) {
  Row row;
  row.kind = Row::Kind::kGroup;
  row.label = label;
  return row;
}

// Rows from the launcher's tables and texts.
class Builder {
 public:
  explicit Builder(const Texts& t) : t_(t) {}

  const char* WhenText(When when) const {
    return when == When::kNow ? t_.now : when == When::kNextSong ? t_.next_song : t_.restart;
  }

  // One of `values` (raw, as the options file has them), shown as `names`.
  Row Choice(const std::string& key, std::vector<std::string> values, std::vector<std::string> names,
             const std::string& default_value, bool quoted, const char* label, const char* hint, const char* help,
             When when, void (*apply)() = nullptr) const {
    Row row;
    row.kind = Row::Kind::kChoice;
    row.label = label;
    row.hint = hint ? hint : "";
    row.when = WhenText(when);
    const std::string_view all = help ? help : hint ? hint : "";
    row.help = std::string(all.substr(0, all.find('|')));
    row.values = std::move(names);
    const auto index_of = [values](const std::string& value) {
      const auto found =
          std::find_if(values.begin(), values.end(), [&](const std::string& v) { return SameValue(v, value); });
      return found == values.end() ? -1 : int32_t(found - values.begin());
    };
    row.default_index = index_of(default_value);
    row.get = [key, default_value, index_of] {
      const int32_t index = index_of(Value(key, default_value));
      return index >= 0 ? index : std::max(0, index_of(default_value));
    };
    row.set = [key, values, quoted, when, apply](int32_t index) {
      if (index >= 0 && size_t(index) < values.size()) Set(key, values[size_t(index)], quoted, when, apply);
    };
    return row;
  }

 private:
  const Texts& t_;
};

// --- The sections, from the table both places have (src/settings_table.cpp): values read and written by
// src/web_settings.cpp.

namespace table = settings_table;

// English names of the table's choices; a switch, a choice or, for lists of stages and characters, a line that opens them.
void AddRow(Section& section, const Texts& t, const table::Row& entry, const std::shared_ptr<bool>& open) {
  if (!web_settings::Has(entry)) return;
  const std::string_view values = entry.values;
  const char* const when = entry.when == table::When::kNow       ? t.now
                           : entry.when == table::When::kNextSong ? t.next_song
                                                                  : t.restart;
  const auto shown = [&entry, open] { return (!open || *open) && web_settings::Shown(entry); };
  if (values == "@list") {
    const std::vector<web_settings::Item> items = web_settings::Items(entry.name);
    if (items.empty()) return;
    // The ids that are off, as the row's switches have them now.
    const auto off = std::make_shared<std::set<std::string>>();
    const std::string now = web_settings::Read(entry);
    for (size_t at = 0; at < now.size();) {
      const size_t end = std::min(now.find('|', at), now.size());
      if (end > at) off->insert(now.substr(at, end - at));
      at = end + 1;
    }
    const auto list = std::make_shared<bool>(false);
    Row head;
    head.kind = Row::Kind::kButton;
    head.label = entry.label;
    head.hint = std::to_string(std::count_if(items.begin(), items.end(),
                                             [&](const web_settings::Item& item) { return !off->contains(item.id); })) +
                " of " + std::to_string(items.size()) + " on";
    head.help = std::string(entry.help) + " Press to open or close the list.";
    head.when = when;
    head.shown = shown;
    head.press = [list] { *list = !*list; };
    section.rows.push_back(std::move(head));
    std::string group;
    for (const web_settings::Item& item : items) {
      if (item.group != group && !item.group.empty()) {
        Row title = Group(item.group.c_str());
        title.shown = [list, shown] { return *list && shown(); };
        section.rows.push_back(std::move(title));
      }
      group = item.group;
      Row row;
      row.kind = Row::Kind::kSwitch;
      row.label = item.name;
      row.help = entry.help;
      row.when = when;
      row.default_index = 1;
      row.shown = [list, shown] { return *list && shown(); };
      row.get = [off, id = item.id] { return off->contains(id) ? 0 : 1; };
      row.set = [off, id = item.id, &entry](int32_t value) {
        if (value) off->erase(id);
        else off->insert(id);
        std::string all;
        for (const std::string& one : *off) all += (all.empty() ? "" : "|") + one;
        web_settings::Write(entry, all);
      };
      section.rows.push_back(std::move(row));
    }
    return;
  }
  std::vector<web_settings::Choice> choices = web_settings::ChoicesOf(entry);
  const std::string standard = web_settings::Default(entry);
  // One that is not of the row's steps (a measured lag, two keys for a button) stays in it.
  const auto keep = [&](const std::string& value) {
    if (std::any_of(choices.begin(), choices.end(),
                    [&](const web_settings::Choice& c) { return SameValue(c.value, value); })) {
      return;
    }
    web_settings::Choice extra{value, value + entry.unit};
    if (values == "@keys") {
      extra.text.clear();
      for (size_t at = 0; at < value.size();) {
        const size_t end = std::min(value.find(',', at), value.size());
        const std::string key = value.substr(at, end - at);
        const auto found = std::find_if(choices.begin(), choices.end(),
                                        [&](const web_settings::Choice& c) { return c.value == key; });
        extra.text += (extra.text.empty() ? "" : " / ") + (found == choices.end() ? key : found->text);
        at = end + 1;
      }
      if (extra.text.empty()) extra.text = "None";
      choices.insert(choices.begin(), std::move(extra));
      return;
    }
    const double number = std::strtod(value.c_str(), nullptr);
    const auto after = std::find_if(choices.begin(), choices.end(), [&](const web_settings::Choice& c) {
      return std::strtod(c.value.c_str(), nullptr) > number;
    });
    choices.insert(after, std::move(extra));
  };
  // The game's own values come a moment after the menu opens, so theirs are not looked at here.
  const bool lag = std::string_view(entry.name).starts_with("game.lag_");
  if (values == "@keys") {
    std::vector<web_settings::Choice> single = choices;
    keep(standard);
    if (web_settings::Read(entry) != standard) keep(web_settings::Read(entry));
  }
  Row row;
  row.kind = values.empty() ? Row::Kind::kSwitch : Row::Kind::kChoice;
  row.label = entry.label;
  row.help = entry.help;
  row.when = when;
  row.shown = shown;
  std::vector<std::string> raw;
  for (const web_settings::Choice& choice : choices) {
    raw.push_back(choice.value);
    if (row.kind == Row::Kind::kChoice) row.values.push_back(choice.text);
  }
  const auto index_of = [raw, lag](const std::string& value) {
    for (size_t i = 0; i < raw.size(); ++i) {
      if (SameValue(raw[i], value)) return int32_t(i);
    }
    if (!lag) return -1;
    // A measured lag between two steps: the nearest.
    int32_t best = 0;
    for (size_t i = 0; i < raw.size(); ++i) {
      if (std::abs(std::atoi(raw[i].c_str()) - std::atoi(value.c_str())) <
          std::abs(std::atoi(raw[size_t(best)].c_str()) - std::atoi(value.c_str()))) {
        best = int32_t(i);
      }
    }
    return best;
  };
  row.default_index = index_of(standard);
  row.get = [&entry, index_of] { return std::max(0, index_of(web_settings::Read(entry))); };
  row.set = [&entry, raw](int32_t index) {
    if (index >= 0 && size_t(index) < raw.size()) web_settings::Write(entry, raw[size_t(index)]);
  };
  section.rows.push_back(std::move(row));
}

// Only where the native renderer draws the game (not on a PS5).
void AddRenderer(Section& section, const Builder& b, const Texts& t, const launcher::Texts& l) {
  if (!native_x_renderer::Renders()) return;
  section.rows.push_back(Group(t.image));
  // The launcher's Graphics page: NativeXRenderer reads them as it starts. With DLSS or FSR 3.1 the antialiasing is
  // theirs, chosen in the launcher.
  const std::string antialiasing = Value("native_x_renderer_antialiasing", "smaa");
  if (antialiasing == "off" || antialiasing == "fxaa" || antialiasing == "smaa") {
    section.rows.push_back(b.Choice("native_x_renderer_antialiasing", {"off", "fxaa", "smaa"}, {l.off, "FXAA", "SMAA"},
                                    "smaa", true, l.antialiasing, l.antialiasing_hint_no_dlaa, nullptr,
                                    When::kRestart));
  }
  section.rows.push_back(b.Choice("native_x_renderer_shadow_scale", {"0", "2", "4"},
                                  {"Original", l.shadows_high, l.shadows_ultra}, "0", false, l.shadows, l.shadows_hint,
                                  nullptr, When::kRestart));
  section.rows.push_back(b.Choice("native_x_renderer_ao", {"off", "low", "medium", "high", "ultra"},
                                  {"Original", l.sharpness_low, l.sharpness_medium, l.sharpness_high, "Ultra"}, "off",
                                  true, l.ambient_occlusion, l.ambient_occlusion_hint, l.ambient_occlusion_help,
                                  When::kRestart));
  section.rows.push_back(b.Choice("native_x_renderer_texture_lod_bias", {"0.0", "-0.5", "-1.0"},
                                  {l.texture_detail_normal, l.texture_detail_sharper, l.texture_detail_sharpest}, "0.0",
                                  false, l.texture_detail, l.texture_detail_hint, l.texture_detail_help,
                                  When::kRestart));
  section.rows.push_back(b.Choice("anisotropic_override", {"0", "2", "3", "4", "5"}, {l.off, "2×", "4×", "8×", "16×"},
                                  "5", false, l.anisotropic, l.anisotropic_hint, nullptr, When::kRestart));
}

// Which section the next opening starts in: "sound" from a song's pause, "system" after the import screen, else none.
std::atomic<const char*> g_start{nullptr};

rex::ui::GameMenuPage Build(uint32_t language) {
  const Texts& t = TextsFor(language);
  SetInt("ghwor_set_ask", 1);
  g_file = ingame_menu::ReadOptions();
  const char* const start = g_start.exchange(nullptr);
  const bool song = InSong();
  rex::ui::GameMenuPage page;
  page.eyebrow = "GH: INFINITY";
  page.title = t.title;
  std::string_view id;
  std::shared_ptr<bool> open;  // the fold the rows are in
  bool in = false;             // the section is shown
  const auto rows = table::Table();
  for (size_t i = 0; i < rows.size(); ++i) {
    const table::Row& entry = rows[i];
    if (entry.kind == table::Kind::kHeading) {
      if (in && id == "graphics") AddRenderer(page.sections.back(), Builder(t), t, launcher::TextsFor(language));
      id = entry.name;
      open.reset();
      // Not in a song: its pause has the highway's own menu (BACK, src/ingame_menu.cpp), with the highway in view, and
      // the notes are made as it starts.
      in = !song || (id != "highway" && id != "cheats");
      if (!in) continue;
      Section section;
      section.title = entry.label;
      section.subtitle = (id == "highway" || id == "gameplay") && player_choices::On() ? t.own_sub : entry.help;
      if (start && id == start) page.start_section = int32_t(page.sections.size());
      page.sections.push_back(std::move(section));
      continue;
    }
    if (!in) continue;
    Section& section = page.sections.back();
    if (entry.kind == table::Kind::kRow) {
      AddRow(section, t, entry, open);
      continue;
    }
    if (entry.kind == table::Kind::kAction) {
      if (std::string_view(entry.name) == "pad_default") {
        Row row;
        row.kind = Row::Kind::kButton;
        row.label = entry.label;
        row.help = entry.help;
        row.press = [] {
          for (const table::Row& one : table::Table()) {
            if (one.kind == table::Kind::kRow && std::string_view(one.name).starts_with(song_buttons::kPrefix)) {
              web_settings::Write(one, web_settings::Default(one));
            }
          }
        };
        section.rows.push_back(std::move(row));
        continue;
      }
#ifdef __PROSPERO__
      if (song) continue;
      Row row;
      row.kind = Row::Kind::kButton;
      row.label = entry.label;
      row.help = entry.help;
      row.press = [name = std::string_view(entry.name)] {
        using problem_notes::Did;
        if (name == "controls") problem_notes::Now(Did::kControls), controls_screen::Open();
        else if (name == "import") problem_notes::Now(Did::kImports), import_screen::Open();
        else if (name == "report") report_screen::Open();
        else problem_notes::Now(Did::kGuitar), guitar_screen::Open();
        if (rex::ui::IUISystem* ui = g_ui.load(std::memory_order_acquire)) ui->CloseSettingsMenu();
      };
      section.rows.push_back(std::move(row));
#endif
      continue;
    }
    open.reset();
    // Shown while a row after it is.
    std::vector<const table::Row*> after;
    for (size_t k = i + 1; k < rows.size() && rows[k].kind == table::Kind::kRow; ++k) {
      if (web_settings::Has(rows[k])) after.push_back(&rows[k]);
    }
    const auto any = [after] {
      return std::any_of(after.begin(), after.end(), [](const table::Row* row) { return web_settings::Shown(*row); });
    };
    Row title = Group(entry.label);
    title.shown = any;
    if (entry.kind == table::Kind::kFold) {
      open = std::make_shared<bool>(false);
      title.kind = Row::Kind::kButton;
      title.help = "Press to open or close.";
      title.press = [open] { *open = !*open; };
    }
    section.rows.push_back(std::move(title));
  }
  REXLOG_INFO("[settings menu] opened{}", !song ? "" : PartyPlay() ? " in Party Play" : " over a song's pause");
  return page;
}

void Closed() {
  ingame_menu::Save();  // the pictures' rows are its own
  ingame_menu::SaveOptions(std::exchange(g_changed, {}));
  if (GetInt("ghwor_set_save") == 1) SetInt("ghwor_set_save", 2);  // ghwor_set_watch has the game save it
}

// F1, where the menu may open at once.
class OpeningKey final : public rex::ui::IUIEventListener {
 public:
  void OnUIEvent(const rex::ui::UIEvent&) override {}
  void OnInputEvent(rex::InputEvent& event) override {
    if (event.type != rex::InputEvent::Type::kKeyDown || event.repeat || event.key != rex::VirtualKey::kF1) return;
    rex::ui::IUISystem* ui = g_ui.load(std::memory_order_acquire);
    if (!ui || ui->IsExclusiveInputActive() || !MayOpen() || !Ready()) return;
    ui->OpenSettingsMenu(0);
    event.handled = true;
  }
};

}  // namespace

void Register(rex::ui::IUISystem& ui) {
  if (!GetSettings().settings_menu.Get()) return;
  rex::ui::GameMenuConfig config;
  config.build = Build;
  config.condition = MayOpen;
  config.hint = Hint;
  config.card_small = true;
  config.ready = Ready;
  config.withheld = Withheld;
  config.closed = Closed;
  config.button = rex::hid::kPadStart | rex::hid::kPadBack;
  config.hold_seconds = 1.0f;
  config.card_label = TextsFor(SettingValue<uint32_t>("kernel.user_language", 1)).title;
  ui.SetSettingsMenu(std::move(config));
  static OpeningKey key;
  // Never let go: at the program's end the UI system is gone before this file's statics.
  static auto* const keys = new rex::ScopeGuard(ui.AddEventListener(key));
  (void)keys;
  g_ui.store(&ui, std::memory_order_release);
  REXLOG_INFO("[settings menu] START + BACK held, or F1, opens the settings (ghwor.settings_menu = false turns it off)");
}

// Sound and Cheats, the game's own, and the first player's lag and lefty modes. The game keeps the values in its save and
// its players' info, so its scripts read and set them (ghwor_set_watch, src/imported_scripts.cpp): asked for as the menu
// opens, each change marked in $ghwor_set_todo (src/web_settings.cpp).
constexpr uint32_t kVolumes = 9;  // the ninth: the microphone's EQ
constexpr uint32_t kCheats = 17;  // ghwor_set_cheat_names' order
constexpr uint32_t kPlayer = 4;   // the audio lag, the video lag, lefty guitar, lefty drums

uint32_t GlobalsBytes() { return 4 * 20 + 512 + 6 * 20 + 4 * 16 + 4 * (2 * (kVolumes + kCheats + kPlayer)); }

void SetGlobals(uint8_t* base, guest_qb::Arena& arena) {
  using guest_qb::QbKey;
  using guest_qb::SetGlobal;
  const Texts& t = TextsFor(SettingValue<uint32_t>("kernel.user_language", 1));
  const auto zeros = [&](const char* name, uint32_t count) {
    return SetGlobal(base, arena, QbKey(name), guest_qb::kTypeArray,
                     guest_qb::MakeArray(base, arena, guest_qb::kTypeInteger, std::vector<uint32_t>(count, 0), 0));
  };
  const bool ok = zeros("ghwor_set_volumes", kVolumes) && zeros("ghwor_set_cheats", kCheats) &&
                  zeros("ghwor_set_player", kPlayer) && zeros("ghwor_set_todo", kVolumes + kCheats + kPlayer) &&
                  SetGlobal(base, arena, QbKey("ghwor_set_ask"), guest_qb::kTypeInteger, 0) &&
                  SetGlobal(base, arena, QbKey("ghwor_set_dirty"), guest_qb::kTypeInteger, 0) &&
                  SetGlobal(base, arena, QbKey("ghwor_set_save"), guest_qb::kTypeInteger, 0) &&
                  SetGlobal(base, arena, QbKey("ghwor_settings_on"), guest_qb::kTypeInteger,
                            GetSettings().settings_menu.Get() ? 1 : 0) &&
                  SetGlobal(base, arena, QbKey("ghwor_settings_open"), guest_qb::kTypeInteger, 0) &&
                  SetGlobal(base, arena, QbKey("ghwor_settings_text"), guest_qb::kTypeWideString,
                            guest_qb::GuestWideString(base, arena, "Infinity")) &&
                  SetGlobal(base, arena, QbKey("ghwor_settings_help"), guest_qb::kTypeWideString,
                            guest_qb::GuestWideString(base, arena, t.item_help));
  if (!ok) REXLOG_WARN("[settings menu] the scripts' globals not made: no item in Options");
}

bool OnMenu() { return MayOpen() && !InSong(); }
void KeepMenu() { SetInt("ghwor_slots_busy", 1); }
void OpenAt(const char* section) {
  rex::ui::IUISystem* const ui = g_ui.load(std::memory_order_acquire);
  if (!ui) return;
  g_start = section;
  ui->OpenSettingsMenu(0);
}

void OnMainFrame() {
  rex::ui::IUISystem* ui = g_ui.load(std::memory_order_acquire);
  if (!ui) return;
  if (const int32_t open = GetInt("ghwor_settings_open"); open == 1 || open == 2) {
    SetInt("ghwor_settings_open", 0);
    g_start = open == 2 ? "sound" : nullptr;
    ui->OpenSettingsMenu(0);
  }
  if (!ui->IsSettingsMenuOpen()) return;
  // The main menu left alone goes to Party Play (mainmenu_freeplay_timer): not while its settings are open.
  SetInt("ghwor_slots_busy", 1);
  // A song on its way (online, another player chose it): the menu does not cover it.
  if (LoadingShown() || !Ready()) ui->CloseSettingsMenu();
}

}  // namespace ghwor::settings_menu
