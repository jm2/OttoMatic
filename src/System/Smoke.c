//
// Smoke.c
// Developer-only unattended smoke runs (see smoke.h).
//

#include "game.h"
#include "smoke.h"

#include <stdio.h>

SmokeOptions gSmoke =
{
	.target = kSmokeTarget_None,
	.levelNum = -1,
	.frames = 0,
	.dumpPath = NULL,
	.framesDrawn = 0,
	.dumpFailed = false,
};

static bool ParseInt(const char* text, int minValue, int maxValue, int* out)
{
	if (!text || !*text)
		return false;

	char* end = NULL;
	long value = SDL_strtol(text, &end, 10);
	if (!end || *end != '\0' || value < minValue || value > maxValue)
		return false;

	*out = (int) value;
	return true;
}

bool Smoke_ParseCommandLine(int argc, char** argv, char* errorMessage, int errorMessageSize)
{
	bool sawFrames = false;

	for (int i = 1; i < argc; i++)
	{
		const char* arg = argv[i];
		const char* next = (i + 1 < argc) ? argv[i + 1] : NULL;

		if (0 == SDL_strcmp(arg, "--smoke-level"))
		{
			if (!ParseInt(next, 0, NUM_LEVELS - 1, &gSmoke.levelNum))
			{
				SDL_snprintf(errorMessage, errorMessageSize, "--smoke-level expects a level number from 0 to %d", NUM_LEVELS - 1);
				return false;
			}
			gSmoke.target = kSmokeTarget_Level;
			i++;
		}
		else if (0 == SDL_strcmp(arg, "--smoke-menu"))
		{
			gSmoke.target = kSmokeTarget_MainMenu;
		}
		else if (0 == SDL_strcmp(arg, "--smoke-frames"))
		{
			if (!ParseInt(next, 1, SMOKE_MAX_FRAMES, &gSmoke.frames))
			{
				SDL_snprintf(errorMessage, errorMessageSize, "--smoke-frames expects a number from 1 to %d", SMOKE_MAX_FRAMES);
				return false;
			}
			sawFrames = true;
			i++;
		}
		else if (0 == SDL_strcmp(arg, "--smoke-size"))
		{
			int w = 0, h = 0;
			char trailing = 0;
			if (!next || 2 != SDL_sscanf(next, "%dx%d%c", &w, &h, &trailing)
				|| w < 64 || h < 64 || w > 8192 || h > 8192)
			{
				SDL_snprintf(errorMessage, errorMessageSize, "--smoke-size expects WIDTHxHEIGHT, e.g. 1280x720");
				return false;
			}
			gSmoke.windowWidth = w;
			gSmoke.windowHeight = h;
			i++;
		}
		else if (0 == SDL_strcmp(arg, "--smoke-dump"))
		{
			if (!next || !*next)
			{
				SDL_snprintf(errorMessage, errorMessageSize, "--smoke-dump expects a file path");
				return false;
			}
			gSmoke.dumpPath = next;
			i++;
		}
	}

	if (gSmoke.target == kSmokeTarget_None && (sawFrames || gSmoke.dumpPath || gSmoke.windowWidth))
	{
		SDL_snprintf(errorMessage, errorMessageSize, "--smoke-frames, --smoke-size and --smoke-dump require --smoke-level or --smoke-menu");
		return false;
	}

	if (gSmoke.target != kSmokeTarget_None && !sawFrames)
	{
		SDL_snprintf(errorMessage, errorMessageSize, "--smoke-level and --smoke-menu require --smoke-frames");
		return false;
	}

	return true;
}

static bool DumpBackBuffer(const char* path, int width, int height)
{
	if (width <= 0 || height <= 0)
		return false;

	size_t rowBytes = (size_t) width * 4;
	uint8_t* pixels = (uint8_t*) SDL_calloc((size_t) height, rowBytes);
	if (!pixels)
		return false;

	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	if (glGetError() != GL_NO_ERROR)
	{
		SDL_free(pixels);
		return false;
	}

	FILE* file = fopen(path, "wb");
	if (!file)
	{
		SDL_free(pixels);
		return false;
	}

	bool ok = fprintf(file, "P6\n%d %d\n255\n", width, height) > 0;

	// GL rows run bottom-up; PPM rows run top-down.
	for (int y = height - 1; ok && y >= 0; y--)
	{
		const uint8_t* src = pixels + (size_t) y * rowBytes;
		for (int x = 0; ok && x < width; x++)
		{
			ok = fwrite(src + x * 4, 1, 3, file) == 3;
		}
	}

	ok = (0 == fclose(file)) && ok;
	SDL_free(pixels);
	return ok;
}

bool Smoke_OnFrameRendered(int pixelWidth, int pixelHeight)
{
	if (!Smoke_IsActive())
		return false;

	gSmoke.framesDrawn++;

	if (gSmoke.framesDrawn == gSmoke.frames && gSmoke.dumpPath)
	{
		if (!DumpBackBuffer(gSmoke.dumpPath, pixelWidth, pixelHeight))
		{
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SMOKE: couldn't write frame dump to %s", gSmoke.dumpPath);
			gSmoke.dumpFailed = true;
		}
	}

	return Smoke_IsDone();
}

bool Smoke_IsDone(void)
{
	return Smoke_IsActive() && gSmoke.framesDrawn >= gSmoke.frames;
}
