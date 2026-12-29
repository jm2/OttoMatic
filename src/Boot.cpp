// OTTO MATIC ENTRY POINT
// (C) 2025 Iliyas Jorio
// This file is part of Otto Matic. https://github.com/jorio/ottomatic

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "Pomme.h"
#include "PommeInit.h"
#include "PommeFiles.h"

#if defined(__ANDROID__)
#include "assetextract.h"
#endif

extern "C"
{
	#include "game.h"
	#include "smoke.h"

	SDL_Window* gSDLWindow = nullptr;
	FSSpec gDataSpec;
	int gCurrentAntialiasingLevel;
}

static fs::path FindGameData(const char* executablePath)
{
	fs::path dataPath;

	int attemptNum = 0;

#if defined(__ANDROID__)
	// APK assets are extracted to app-private storage before the game starts.
	char* prefPath = SDL_GetPrefPath("Pangea Software", "OttoMatic");
	if (prefPath)
	{
		dataPath = fs::path(prefPath) / "Data";
		SDL_free(prefPath);
		attemptNum = 3;		// no fallback locations on Android
		goto verify;
	}
#endif

#if !(__APPLE__)
	attemptNum++;		// skip macOS special case #0
#endif

	if (!executablePath)
		attemptNum = 2;

tryAgain:
	switch (attemptNum)
	{
		case 0:			// special case for Apple app bundles
			dataPath = executablePath;
#if defined(__IOS__) || defined(__TVOS__)
			dataPath = dataPath.parent_path() / "Data";		// iOS/tvOS bundles are flat
#else
			dataPath = dataPath.parent_path().parent_path() / "Resources";
#endif
			break;

		case 1:
			dataPath = executablePath;
			dataPath = dataPath.parent_path() / "Data";
			break;

		case 2:
			dataPath = "Data";
			break;

		default:
			throw std::runtime_error("Couldn't find the Data folder.");
	}

#if defined(__ANDROID__)
verify:
#endif
	attemptNum++;

	dataPath = dataPath.lexically_normal();

	// Set data spec -- Lets the game know where to find its asset files
	gDataSpec = Pomme::Files::HostPathToFSSpec(dataPath / "System");

	FSSpec someDataFileSpec;
	OSErr iErr = FSMakeFSSpec(gDataSpec.vRefNum, gDataSpec.parID, ":System:gamecontrollerdb.txt", &someDataFileSpec);
	if (iErr)
	{
		goto tryAgain;
	}

	return dataPath;
}

static void Boot(int argc, char** argv)
{
	SDL_SetAppMetadata(GAME_FULL_NAME, GAME_VERSION, GAME_IDENTIFIER);
#if _DEBUG
	SDL_SetLogPriorities(SDL_LOG_PRIORITY_VERBOSE);
#else
	SDL_SetLogPriorities(SDL_LOG_PRIORITY_INFO);
#endif

	// Parse developer-only smoke test options
	{
		char smokeError[256] = "";
		if (!Smoke_ParseCommandLine(argc, argv, smokeError, sizeof(smokeError)))
		{
			throw std::invalid_argument(smokeError);
		}
	}

	// Start our "machine"
	Pomme::Init();

	// Find path to game data folder
	const char* executablePath = argc > 0 ? argv[0] : NULL;

#if defined(__ANDROID__)
	{
		char* prefPath = SDL_GetPrefPath("Pangea Software", "OttoMatic");
		if (!prefPath)
			throw std::runtime_error("Couldn't locate Android asset storage.");
		fs::path assetRoot(prefPath);
		SDL_free(prefPath);
		ExtractAndroidAssets(assetRoot);
	}
#endif

	fs::path dataPath = FindGameData(executablePath);

	// Load game prefs before starting
	LoadPrefs();

	if (Smoke_IsActive())
	{
		// Smoke runs must not depend on whatever the local prefs file says.
		InitDefaultPrefs();
		gGamePrefs.fullscreen = false;
		gGamePrefs.vsync = false;
		gGamePrefs.music = false;
	}

	// Keep touch and mouse/pen input streams strictly separated so desktop mice,
	// pens, trackpads, and synthetic touch-to-mouse events never spuriously
	// activate or dismiss the touch overlay.
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

	// Smoke runs may request a specific size; the offscreen video driver's
	// surface keeps the size the window was created with.
	const int initialWindowWidth = gSmoke.windowWidth > 0 ? gSmoke.windowWidth : 640;
	const int initialWindowHeight = gSmoke.windowHeight > 0 ? gSmoke.windowHeight : 480;

#if !defined(OTTO_IOS_ANGLE)
retryVideo:
#endif
	// Initialize SDL video subsystem
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		throw std::runtime_error("Couldn't initialize SDL video subsystem.");
	}

	// Create window
#if defined(OTTO_IOS_ANGLE)
	// ANGLE renders through a CAMetalLayer; OGL_Support.c creates the EGL context.
	gCurrentAntialiasingLevel = gGamePrefs.antialiasingLevel;

	gSDLWindow = SDL_CreateWindow(
		GAME_FULL_NAME " " GAME_VERSION, initialWindowWidth, initialWindowHeight,
		SDL_WINDOW_METAL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);

	if (!gSDLWindow)
	{
		throw std::runtime_error("Couldn't create SDL window.");
	}
#else
#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__) || defined(OTTO_USE_GLES3)
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);		// avoids z-fighting on mobile GPUs that default to 16
#elif defined(__APPLE__)
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
#else
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
#endif

	gCurrentAntialiasingLevel = gGamePrefs.antialiasingLevel;
	if (gCurrentAntialiasingLevel != 0)
	{
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 1 << gCurrentAntialiasingLevel);
	}

	gSDLWindow = SDL_CreateWindow(
		GAME_FULL_NAME " " GAME_VERSION, initialWindowWidth, initialWindowHeight,
		SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);

	if (!gSDLWindow)
	{
		if (gCurrentAntialiasingLevel != 0)
		{
			SDL_Log("Couldn't create SDL window with the requested MSAA level. Retrying without MSAA...");

			// retry without MSAA
			gGamePrefs.antialiasingLevel = 0;
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
			goto retryVideo;
		}
		else
		{
			throw std::runtime_error("Couldn't create SDL window.");
		}
	}
#endif

	// Init gamepad subsystem
	SDL_Init(SDL_INIT_GAMEPAD);
	auto gamecontrollerdbPath8 = (dataPath / "System" / "gamecontrollerdb.txt").u8string();
	if (-1 == SDL_AddGamepadMappingsFromFile((const char*)gamecontrollerdbPath8.c_str()))
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, GAME_FULL_NAME, "Couldn't load gamecontrollerdb.txt!", gSDLWindow);
	}
}

static void Shutdown()
{
	// Always restore the user's mouse acceleration before exiting.
	SetMacLinearMouse(false);

	Pomme::Shutdown();

	if (gSDLWindow)
	{
		SDL_DestroyWindow(gSDLWindow);
		gSDLWindow = NULL;
	}

	SDL_Quit();
}

int main(int argc, char** argv)
{
	bool success = true;
	std::string uncaught = "";

	try
	{
		Boot(argc, argv);
		GameMain();
	}
	catch (Pomme::QuitRequest&)
	{
		// no-op, the game may throw this exception to shut us down cleanly
	}
#if !(_DEBUG)
	// In release builds, catch anything that might be thrown by GameMain
	// so we can show an error dialog to the user.
	catch (std::exception& ex)		// Last-resort catch
	{
		success = false;
		uncaught = ex.what();
	}
	catch (...)						// Last-resort catch
	{
		success = false;
		uncaught = "unknown";
	}
#endif

	Shutdown();

	if (Smoke_IsActive())
	{
		if (success && Smoke_IsDone() && !gSmoke.dumpFailed)
		{
			SDL_Log("SMOKE: OK (%d frames)", gSmoke.framesDrawn);
		}
		else
		{
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SMOKE: FAILED after %d of %d frames", gSmoke.framesDrawn, gSmoke.frames);
			success = false;
		}
	}

	if (!success)
	{
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Uncaught exception: %s", uncaught.c_str());
		SDL_ShowSimpleMessageBox(0, GAME_FULL_NAME, uncaught.c_str(), nullptr);
	}

	return success ? 0 : 1;
}
