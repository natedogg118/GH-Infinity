// ghwor - Discord Rich Presence: the song playing on the player's Discord profile (docs/technical/discord.md).
#pragma once

namespace ghwor::discord {

#ifdef __PROSPERO__
// The PS5 has no Discord program: nothing is built of it.
inline void Start() {}
inline void SongStarted() {}
inline void SongEnded() {}
inline void Stop() {}
#else

// The game started: Discord's program looked for, on a thread of its own. OnTitleLaunch.
void Start();

// The music of a song starts (SAP_Play, src/song_sync.cpp; the game's main thread).
void SongStarted();

// The music stopped, unloaded or the song player shut down (src/song_sync.cpp): in the menus.
void SongEnded();

// The game ends: guest memory is not read any more. OnTitleExit, OnShutdown.
void Stop();

#endif

}  // namespace ghwor::discord
