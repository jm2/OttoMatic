//
// tvos_storage.h
// tvOS-only persistent storage bridge.
//
// On tvOS the only app-writable directory (where Pomme's preferences folder
// resolves) is purgeable: the system can reclaim it at any time, silently
// wiping the player's prefs, high scores and saved games. Apps are expected to
// keep small amounts of state (up to ~1 MB) in NSUserDefaults instead.
//
// This bridge stores each save file's exact bytes under its Mac-style path
// (e.g. ":OttoMatic:Preferences6"), so File.c and HighScores.c can redirect
// their load/save chokepoints to it on tvOS without changing file layouts.
//
// Implemented in TVOSStorage.m (compiled only for the tvOS target).
//

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum
{
	kTVOSStorage_OK = 0,			// success
	kTVOSStorage_NotFound = 1,		// no value stored yet (e.g. first launch)
	kTVOSStorage_Corrupt = 2,		// stored blob has the wrong length
	kTVOSStorage_Error = 3,			// bad arguments / internal failure
};

// Stores header followed by payload under `key`, matching the byte layout the
// desktop build writes to the same file. Either part may be empty.
int TVOS_SaveUserData(const char* key, const void* header, long headerLength, const void* payload, long payloadLength);

// Loads exactly headerLength + payloadLength bytes stored under `key`.
// `header` receives the first headerLength bytes (may be NULL if headerLength is 0).
int TVOS_LoadUserData(const char* key, void* header, long headerLength, void* payload, long payloadLength);

// Removes the value stored under `key`. Missing keys are not an error.
void TVOS_DeleteUserData(const char* key);

#ifdef __cplusplus
}
#endif
