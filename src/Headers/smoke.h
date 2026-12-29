//
// smoke.h
// Developer-only command line options for unattended, deterministic smoke runs.
//
// A smoke run boots straight into a level (or the main menu) without the
// legal screen and level intro, steps the simulation at a fixed 60 Hz with a
// fixed random seed, optionally writes the last rendered frame to a binary
// PPM file, then quits. CI uses it to check that every level loads and draws
// under each renderer backend.
//

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SMOKE_MAX_FRAMES		36000
#define SMOKE_FIXED_FPS			60.0f
#define SMOKE_RANDOM_SEED		0x0770AA7Cu

typedef enum
{
	kSmokeTarget_None = 0,
	kSmokeTarget_Level,
	kSmokeTarget_MainMenu,
} SmokeTarget;

typedef struct
{
	SmokeTarget	target;
	int			levelNum;				// valid when target == kSmokeTarget_Level
	int			frames;					// frames to render before quitting
	const char*	dumpPath;				// optional PPM path for the last frame
	int			windowWidth;			// optional window size (0 = default 640x480)
	int			windowHeight;
	int			framesDrawn;			// frames rendered so far
	bool		dumpFailed;
} SmokeOptions;

extern SmokeOptions gSmoke;

// Parses smoke options out of argv. Returns false and fills errorMessage when
// an option is malformed. Unrelated arguments are ignored.
bool Smoke_ParseCommandLine(int argc, char** argv, char* errorMessage, int errorMessageSize);

static inline bool Smoke_IsActive(void)
{
	return gSmoke.target != kSmokeTarget_None;
}

// Called by the renderer just before it presents a frame. Dumps the back
// buffer when this is the last smoke frame. Returns true when the run is done.
bool Smoke_OnFrameRendered(int pixelWidth, int pixelHeight);

// True once the requested number of frames has been rendered.
bool Smoke_IsDone(void);

#ifdef __cplusplus
}
#endif
