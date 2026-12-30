// ghwor - the stages that hold 120 FPS on the PS5. The only ones that can be played on while the game runs at 120: every
// other stage, also one that we do not know (a player's own), is for the 60 FPS mode (venues.cpp).
#pragma once

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string>
#include <string_view>

namespace fast_venues {

// The LevelZones keys, in lower case, never an encore entry's. Each was measured on the PS5 at 1440p: at most about 10 late
// frames in 10,000 (the number after the name), those of a song's start not counted. Add a stage only with a measurement of
// its own (docs/PS5.md, "Only tested stages at 120 FPS").
inline constexpr std::string_view kKeys[] = {
    "load_z_awardshow",      // Everpop Awards 5.9
    "load_z_ballpark",       // AT&T Park 0.1
    "load_z_bayou",          // Swamp Shack 0.0
    "load_z_canyon",         // Grand Canyon 0.0
    "load_z_carhenge",       // Guitarhenge 0.0
    "load_z_castle",         // Will Heilm's Keep 1.5
    "load_z_credits",        // Beast Dethroned 0.0
    "load_z_cube",           // Hypersphere 0.0
    "load_z_donnington",     // Donington Park 0.0
    "load_z_fairgrounds",    // Strutter's Farm 0.0
    "load_z_frankenstrat",   // The Netherlands 0.0
    "load_z_frathouse",      // Phi Psi Kappa 0.0
    "load_z_freakshow",      // Sideshow 3.5
    "load_z_ghsh_london",    // London Sewerage System 1.7
    "load_z_ghvh_berlin",    // Berlin 0.0
    "load_z_ghwt_credits",   // Sunna's Chariot 0.0
    "load_z_gorge",          // Red River Canyon 7.0
    "load_z_greatwall",      // The Great Wall of China 6.7
    "load_z_harbor",         // Pang Tang Bay 1.7
    "load_z_hob",            // House of Blues 0.0
    "load_z_icecap",         // Polar Ice Cap 0.0
    "load_z_icecave",        // The Ice Cave 0.0
    "load_z_justice",        // Damaged Justice Tour 0.0
    "load_z_la_block_party", // Los Angeles 1.5
    "load_z_lhc",            // Club Boson 0.0
    "load_z_london",         // London 0.0
    "load_z_mansionstudio",  // Paramourn Manor 0.0
    "load_z_meadowlands",    // Meadowlands 0.0
    "load_z_metalfest",      // Ozzfest 0.0
    "load_z_military",       // Rock Brigade 1.3
    "load_z_modular",        // Rush - 2112 0.0
    "load_z_montreux",       // Smoke & Water Festival 5.8
    "load_z_mop",            // Hammersmith Apollo 0.0
    "load_z_newyork",        // Times Square 2.1
    "load_z_norway",         // Fjord of Swords 3.0
    "load_z_quebec",         // Quebec City 0.0
    "load_z_recordstore",    // Amoeba Records 0.0
    "load_z_rome",           // Rome 1.5
    "load_z_s_stage",        // New York City 0.0
    "load_z_sanfrancisco",   // The Golden Gate 4.5
    "load_z_scifi",          // Tesla's Coil 0.0
    "load_z_soundcheck2",    // Backstage 0.0
    "load_z_space",          // AMP Orbiter 6.5
    "load_z_sphinx",         // The Sphinx 0.0
    "load_z_starwood",       // West Hollywood 0.0
    "load_z_stone",          // The Stone 0.0
    "load_z_studio2",        // Recording Studio 0.0
    "load_z_tokyo",          // Harajuku 1.9
    "load_z_tool",           // Tool 0.0
    "load_z_tushino",        // Tushino Airfield 0.0
    "load_z_visualizer",     // Wormhole 0.0
};

/** Whether the stage of this LevelZones key holds 120 FPS; its encore entry (<key>_encore) is the same stage. */
inline bool Holds120(std::string_view key) {
  std::string s(key);
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  if (constexpr std::string_view kEncore = "_encore"; s.ends_with(kEncore)) s.resize(s.size() - kEncore.size());
  return std::find(std::begin(kKeys), std::end(kKeys), s) != std::end(kKeys);
}

}  // namespace fast_venues
