// INPUT.C
// (c)2023 Iliyas Jorio
// This file is part of Otto Matic. https://github.com/jorio/ottomatic

#include "game.h"
#include "mousesmoothing.h"
#include "smoke.h"


/***************/
/* CONSTANTS   */
/***************/

enum
{
	KEYSTATE_ACTIVE_BIT		= 0b001,
	KEYSTATE_CHANGE_BIT		= 0b010,
	KEYSTATE_IGNORE_BIT		= 0b100,

	KEYSTATE_OFF			= 0b000,
	KEYSTATE_PRESSED		= KEYSTATE_ACTIVE_BIT | KEYSTATE_CHANGE_BIT,
	KEYSTATE_HELD			= KEYSTATE_ACTIVE_BIT,
	KEYSTATE_UP				= KEYSTATE_OFF | KEYSTATE_CHANGE_BIT,
	KEYSTATE_IGNOREHELD		= KEYSTATE_OFF | KEYSTATE_IGNORE_BIT,
};

#define kJoystickDeadZone				(33 * 32767 / 100)
#define kJoystickDeadZone_UI			(66 * 32767 / 100)
#define kJoystickDeadZoneFrac			(kJoystickDeadZone / 32767.0f)
#define kJoystickDeadZoneFracSquared	(kJoystickDeadZoneFrac * kJoystickDeadZoneFrac)

#define kDefaultSnapAngle				OGLMath_DegreesToRadians(10)

/***************/
/* EXTERNALS   */
/***************/

/**********************/
/*     PROTOTYPES     */
/**********************/

typedef uint8_t KeyState;

Boolean				gUserPrefersGamepad = false;
SDL_Gamepad			*gSDLGamepad = NULL;

static KeyState		gMouseButtonState[NUM_SUPPORTED_MOUSE_BUTTONS + 2];
static KeyState		gRawKeyboardState[SDL_SCANCODE_COUNT];
static bool			gKeyPressedThisFrame[SDL_SCANCODE_COUNT];	// latched key-downs, so a press and release within one frame still counts
static bool			gAltEnterThisFrame = false;	// shortcuts come from each key-down's own modifiers, never from the latches
static bool			gCmdQThisFrame = false;
static KeyState		gNeedStates[NUM_CONTROL_NEEDS];

char				gTextInput[64];

static Boolean		gEatMouse = false;
Boolean				gMouseMotionNow = false;

OGLVector2D			gCameraControlDelta;

// Touch overlay (direct touchscreens only). Hidden on boot on every platform;
// shown by a touch, hidden again the moment a keyboard, mouse or gamepad is used.
static TouchControllerState	gTouchState;
static TouchLayout			gTouchLayout;
static bool					gTouchLayoutValid = false;
static float				gTouchLayoutLastW = 0;
static float				gTouchLayoutLastH = 0;
static TouchSafeInsets		gTouchLayoutLastInsets;
static TouchContext			gTouchLayoutLastContext = kTouchContext_Menu;
static TouchConfig			gTouchLayoutLastConfig;
static bool					gBackgroundPausePending = false;
static SDL_AtomicInt		gAppWentToBackground;		// set by the lifecycle watch, which may run on another thread

// Half a turn of camera swivel per 360 logical units of swipe (3/4 of the screen height).
#define kTouchCameraRadiansPerUnit	(PI / 360.0f)



/**********************/
/* STATIC FUNCTIONS   */
/**********************/

static OGLVector2D GetThumbStickVector(bool rightStick);
static void RefreshTouchLayout(void);
static void PruneGhostTouchFingers(void);
static void HandleTouchEvent(const SDL_Event* event);
static void ComputeTouchNeeds(bool touchNeeds[NUM_CONTROL_NEEDS]);
static TouchConfig GetCurrentTouchConfig(void);
static void ProcessLifecycleFlags(void);

static inline void UpdateKeyState(KeyState* state, bool downNow)
{
	switch (*state)	// look at prev state
	{
		case KEYSTATE_HELD:
		case KEYSTATE_PRESSED:
			*state = downNow ? KEYSTATE_HELD : KEYSTATE_UP;
			break;

		case KEYSTATE_OFF:
		case KEYSTATE_UP:
		default:
			*state = downNow ? KEYSTATE_PRESSED : KEYSTATE_OFF;
			break;

		case KEYSTATE_IGNOREHELD:
			*state = downNow ? KEYSTATE_IGNOREHELD : KEYSTATE_OFF;
			break;
	}
}

/**********************/
/* IMPLEMENTATION     */
/**********************/

void InitInput(void)
{
	// Statics outlive an SDL session on Android (main() can re-run in the same
	// process), so start from a clean slate.
	TouchControls_Reset(&gTouchState);
	gTouchLayoutValid = false;
	gBackgroundPausePending = false;

	InstallInputEventWatch();

	// Open a connected gamepad on startup.
	TryOpenGamepad(true);
}

void UpdateInput(void)
{
	gTextInput[0] = '\0';
	gMouseMotionNow = false;
	gEatMouse = false;
	gTouchState.freshTapPending = false;
	gTouchState.pointerTapPending = false;

	RefreshTouchLayout();					// keep the layout fresh for this frame's hit tests

			/**********************/
			/* DO SDL MAINTENANCE */
			/**********************/

	MouseSmoothing_StartFrame();

	int mouseWheelDelta = 0;

	gAltEnterThisFrame = false;
	gCmdQThisFrame = false;

	SDL_PumpEvents();
	SDL_Event event;
	while (SDL_PollEvent(&event))
	{
		switch (event.type)
		{
			case SDL_EVENT_QUIT:
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
				ExitToShell();			// throws Pomme::QuitRequest
				return;

			case SDL_EVENT_WINDOW_RESIZED:
			case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
				gTouchLayoutValid = false;
				break;

			case SDL_EVENT_WINDOW_FOCUS_LOST:
				// On Mac, always restore system mouse accel if cmd-tabbing away from the game
				SetMacLinearMouse(0);
				gEatMouse = true;
				TouchControls_ClearFingers(&gTouchState);		// no stuck buttons across focus loss
				break;

			case SDL_EVENT_WINDOW_MINIMIZED:
				TouchControls_ClearFingers(&gTouchState);
				break;

			case SDL_EVENT_FINGER_DOWN:
			case SDL_EVENT_FINGER_MOTION:
			case SDL_EVENT_FINGER_UP:
			case SDL_EVENT_FINGER_CANCELED:
				HandleTouchEvent(&event);
				break;

			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				if (event.button.which != SDL_TOUCH_MOUSEID)
					HideTouchControls();
				break;

			case SDL_EVENT_WINDOW_FOCUS_GAINED:
				// On Mac, kill mouse accel when focus is regained only if the game has captured the mouse
				if (SDL_GetWindowRelativeMouseMode(gSDLWindow))
					SetMacLinearMouse(1);
				gEatMouse = true;
				break;

			case SDL_EVENT_TEXT_INPUT:
				SDL_snprintf(gTextInput, sizeof(gTextInput), "%s", event.text.text);
				break;

			case SDL_EVENT_MOUSE_MOTION:
				if (event.motion.which != SDL_TOUCH_MOUSEID)
					TouchControls_HandleMouseMotion(&gTouchState, event.motion.xrel, event.motion.yrel);
				if (!gEatMouse)
				{
					gMouseMotionNow = true;
					MouseSmoothing_OnMouseMotion(&event.motion);
				}
				break;

			case SDL_EVENT_MOUSE_WHEEL:
				if (event.wheel.which != SDL_TOUCH_MOUSEID)
					HideTouchControls();
				if (!gEatMouse)
				{
					mouseWheelDelta += event.wheel.y;
					mouseWheelDelta += event.wheel.x;
				}
				break;

			case SDL_EVENT_GAMEPAD_ADDED:
				TryOpenGamepad(false);
				break;

			case SDL_EVENT_GAMEPAD_REMOVED:
				OnJoystickRemoved(event.gdevice.which);
				break;

			case SDL_EVENT_KEY_DOWN:
				gUserPrefersGamepad = false;
				if (!event.key.repeat)			// a held key's auto-repeat isn't a new intent
				{
					HideTouchControls();
					// Android IMEs send backspace as a key-down and key-up in the same
					// batch, which the keyboard state polled below would never show.
					if (event.key.scancode > SDL_SCANCODE_UNKNOWN && event.key.scancode < SDL_SCANCODE_COUNT)
						gKeyPressedThisFrame[event.key.scancode] = true;

					// A modifier tapped and released earlier in the batch is latched too,
					// so check the modifiers this key-down carried, not the latches.
					if (event.key.scancode == SDL_SCANCODE_RETURN && (event.key.mod & SDL_KMOD_ALT))
						gAltEnterThisFrame = true;
					if (event.key.key == SDLK_Q && (event.key.mod & SDL_KMOD_GUI))
						gCmdQThisFrame = true;
				}
				break;

			case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
			case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
				gUserPrefersGamepad = true;
				HideTouchControls();
				break;

			case SDL_EVENT_GAMEPAD_BUTTON_UP:
				gUserPrefersGamepad = true;
				break;

			case SDL_EVENT_GAMEPAD_AXIS_MOTION:
				if (SDL_abs(event.gaxis.value) > 4000)
					HideTouchControls();
				break;
		}
	}

	ProcessLifecycleFlags();

	// --------------------------------------------
	// Evaluate the touch overlay for this frame

	RefreshTouchLayout();
	PruneGhostTouchFingers();
	{
		TouchConfig touchConfig = GetCurrentTouchConfig();
		TouchControls_Evaluate(&gTouchState, &touchConfig, &gTouchLayout);
	}

	bool touchNeeds[NUM_CONTROL_NEEDS];
	ComputeTouchNeeds(touchNeeds);

	// --------------------------------------------
	// Refresh the state of each individual mouse button,
	// including wheelup/wheeldown which we are exposed to the game as buttons

	if (gEatMouse)
	{
		MouseSmoothing_ResetState();
		SDL_memset(gMouseButtonState, KEYSTATE_OFF, sizeof(gMouseButtonState));
	}
	else
	{
		uint32_t mouseButtons = SDL_GetMouseState(NULL, NULL);

		// Actual mouse buttons
		for (int i = 1; i < NUM_SUPPORTED_MOUSE_BUTTONS_PURESDL; i++)
		{
			bool downNow = mouseButtons & SDL_BUTTON_MASK(i);
			UpdateKeyState(&gMouseButtonState[i], downNow);
		}

		// Wheel up/wheel down fake buttons
		UpdateKeyState(&gMouseButtonState[SDL_BUTTON_WHEELUP],		mouseWheelDelta > 0);
		UpdateKeyState(&gMouseButtonState[SDL_BUTTON_WHEELDOWN],	mouseWheelDelta < 0);
	}

	// --------------------------------------------
	// Refresh the state of each individual keyboard key

	int numkeys = 0;
	const bool* keystate = SDL_GetKeyboardState(&numkeys);

	{
		int minNumKeys = numkeys < SDL_SCANCODE_COUNT ? numkeys : SDL_SCANCODE_COUNT;

		for (int i = 0; i < minNumKeys; i++)
			UpdateKeyState(&gRawKeyboardState[i], keystate[i] || gKeyPressedThisFrame[i]);

		// fill out the rest
		for (int i = minNumKeys; i < SDL_SCANCODE_COUNT; i++)
			UpdateKeyState(&gRawKeyboardState[i], gKeyPressedThisFrame[i]);

		SDL_memset(gKeyPressedThisFrame, 0, sizeof(gKeyPressedThisFrame));
	}

	// --------------------------------------------
	// Parse Alt+Enter

	if (gAltEnterThisFrame)
	{
		gGamePrefs.fullscreen = gGamePrefs.fullscreen ? 0 : 1;
		SetFullscreenMode(false);

		gRawKeyboardState[SDL_SCANCODE_RETURN] = KEYSTATE_IGNOREHELD;
	}

	// --------------------------------------------
	// Update need states

	for (int i = 0; i < NUM_CONTROL_NEEDS; i++)
	{
		const KeyBinding* kb = (i < NUM_REMAPPABLE_NEEDS) ? &gGamePrefs.remappableKeys[i] : &kDefaultKeyBindings[i];

		bool downNow = false;

		for (int j = 0; j < KEYBINDING_MAX_KEYS; j++)
			if (kb->key[j] && kb->key[j] < numkeys)
				downNow |= gRawKeyboardState[kb->key[j]] & KEYSTATE_ACTIVE_BIT;

		downNow |= gMouseButtonState[kb->mouseButton] & KEYSTATE_ACTIVE_BIT;

		downNow |= touchNeeds[i];

		if (gSDLGamepad)
		{
			int16_t deadZone = i >= NUM_REMAPPABLE_NEEDS
							   ? kJoystickDeadZone_UI
							   : kJoystickDeadZone;

			for (int j = 0; j < KEYBINDING_MAX_GAMEPAD_BUTTONS; j++)
			{
				switch (kb->gamepad[j].type)
				{
					case kInputTypeButton:
						downNow |= 0 != SDL_GetGamepadButton(gSDLGamepad, kb->gamepad[j].id);
						break;

					case kInputTypeAxisPlus:
						downNow |= SDL_GetGamepadAxis(gSDLGamepad, kb->gamepad[j].id) > deadZone;
						break;

					case kInputTypeAxisMinus:
						downNow |= SDL_GetGamepadAxis(gSDLGamepad, kb->gamepad[j].id) < -deadZone;
						break;

					default:
						break;
				}
			}
		}

		UpdateKeyState(&gNeedStates[i], downNow);
	}


	// -------------------------------------------


			/****************************/
			/* SET PLAYER AXIS CONTROLS */
			/****************************/

	gPlayerInfo.analogControlX = 											// assume no control input
	gPlayerInfo.analogControlZ = 0.0f;

			/* FIRST CHECK ANALOG AXES */

	if (gSDLGamepad)
	{
		OGLVector2D thumbVec = GetThumbStickVector(false);
		if (thumbVec.x != 0 || thumbVec.y != 0)
		{
			gPlayerInfo.analogControlX = thumbVec.x;
			gPlayerInfo.analogControlZ = thumbVec.y;
		}
	}

			/* THEN THE TOUCH STICK OR ARROWS */

	const bool touchGameplay = IsTouchControlsVisible() && gTouchLayout.context == kTouchContext_Gameplay;

	if (touchGameplay
		&& (gTouchState.output.moveX != 0 || gTouchState.output.moveY != 0))
	{
		gPlayerInfo.analogControlX = gTouchState.output.moveX;
		gPlayerInfo.analogControlZ = gTouchState.output.moveY;
	}

			/* NEXT CHECK THE DIGITAL KEYS */


	if (GetNeedState(kNeed_TurnLeft))							// is Left Key pressed?
		gPlayerInfo.analogControlX = -1.0f;
	else
	if (GetNeedState(kNeed_TurnRight))						// is Right Key pressed?
		gPlayerInfo.analogControlX = 1.0f;


	if (GetNeedState(kNeed_Forward))							// is Up Key pressed?
		gPlayerInfo.analogControlZ = -1.0f;
	else
	if (GetNeedState(kNeed_Backward))						// is Down Key pressed?
		gPlayerInfo.analogControlZ = 1.0f;

		/* AND FINALLY SEE IF MOUSE DELTAS ARE BEST */

	const float mouseSensitivityFrac = (float)gGamePrefs.mouseSensitivityLevel / NUM_MOUSE_SENSITIVITY_LEVELS;
	int mdx, mdy;
	MouseSmoothing_GetDelta(&mdx, &mdy);


	if (gGamePrefs.mouseControlsOtto)
	{
		float mouseDX = mdx * mouseSensitivityFrac * .1f;
		float mouseDY = mdy * mouseSensitivityFrac * .1f;

		mouseDX = ClampFloat(mouseDX, -1.0f, 1.0f);					// keep values pinned
		mouseDY = ClampFloat(mouseDY, -1.0f, 1.0f);

		if (fabsf(mouseDX) > fabsf(gPlayerInfo.analogControlX))		// is the mouse delta better than what we've got from the other devices?
			gPlayerInfo.analogControlX = mouseDX;

		if (fabsf(mouseDY) > fabsf(gPlayerInfo.analogControlZ))		// is the mouse delta better than what we've got from the other devices?
			gPlayerInfo.analogControlZ = mouseDY;
	}


			/* UPDATE SWIVEL CAMERA */

	gCameraControlDelta.x = 0;
	gCameraControlDelta.y = 0;

	if (gSDLGamepad)
	{
		OGLVector2D rsVec = GetThumbStickVector(true);
		gCameraControlDelta.x -= rsVec.x * 1.0f;
		gCameraControlDelta.y += rsVec.y * 1.0f;
	}

	if (GetNeedState(kNeed_CameraLeft))
		gCameraControlDelta.x -= 1.0f;

	if (GetNeedState(kNeed_CameraRight))
		gCameraControlDelta.x += 1.0f;

	if (!gGamePrefs.mouseControlsOtto)
		gCameraControlDelta.x -= mdx * mouseSensitivityFrac * 0.04f;

	if (touchGameplay && gTouchState.output.cameraSwipeDX != 0)
	{
		// The camera turns by delta * fps * rate each frame (see Camera.c), so divide
		// those out to make the swivel follow the finger exactly, at any frame rate.
		float fps = gFramesPerSecondFrac > 0.001f ? gFramesPerSecondFrac : (1.0f / 60.0f);
		float rate = gGamePrefs.snappyCameraControl ? 2.5f : PI;
		float radians = gTouchState.output.cameraSwipeDX * kTouchCameraRadiansPerUnit;
		gCameraControlDelta.x -= radians / (fps * rate);			// same sense as swinging with the mouse
	}


	// --------------------------------------------

			/*******************/
			/* CHECK FOR CMD+Q */
			/*******************/
			// When in-game, take a different path (see PlayArea)

	if ((!gIsInGame || gGamePaused) && IsCmdQPressed())
	{
		CleanQuit();
	}
}

void CaptureMouse(Boolean doCapture)
{
	SDL_PumpEvents();	// Prevent SDL from thinking mouse buttons are stuck as we switch into relative mode
	SDL_SetWindowMouseGrab(gSDLWindow, doCapture);
	SDL_SetWindowRelativeMouseMode(gSDLWindow, doCapture);
	if (doCapture)
		SDL_HideCursor();
	else
		SDL_ShowCursor();
//	ClearMouseState();
	EatMouseEvents();
	SetMacLinearMouse(doCapture);
}

void EatMouseEvents(void)
{
	gEatMouse = true;
}

Boolean GetNewKeyState(unsigned short sdlScanCode)
{
	return gRawKeyboardState[sdlScanCode] == KEYSTATE_PRESSED;
}

Boolean GetKeyState(unsigned short sdlScanCode)
{
	return 0 != (gRawKeyboardState[sdlScanCode] & KEYSTATE_ACTIVE_BIT);
}

Boolean UserWantsOut(void)
{
	return GetNewNeedState(kNeed_UIConfirm)
		|| GetNewNeedState(kNeed_UIBack)
		|| GetNewNeedState(kNeed_UIStart)
		|| FlushMouseButtonPress(SDL_BUTTON_LEFT)
		|| TouchControls_ConsumeFreshTap(&gTouchState);		// a tap anywhere dismisses splash and info screens
}

Boolean GetNeedState(int needID)
{
	GAME_ASSERT(needID < NUM_CONTROL_NEEDS);
	return 0 != (gNeedStates[needID] & KEYSTATE_ACTIVE_BIT);
}

Boolean GetNewNeedState(int needID)
{
	GAME_ASSERT(needID < NUM_CONTROL_NEEDS);
	return gNeedStates[needID] == KEYSTATE_PRESSED;
}

Boolean GetNewMouseButtonState(uint8_t sdlButton)
{
	GAME_ASSERT(sdlButton < NUM_SUPPORTED_MOUSE_BUTTONS);
	return KEYSTATE_PRESSED == gMouseButtonState[sdlButton];
}

Boolean FlushMouseButtonPress(uint8_t sdlButton)
{
	GAME_ASSERT(sdlButton < NUM_SUPPORTED_MOUSE_BUTTONS);
	Boolean gotPress = KEYSTATE_PRESSED == gMouseButtonState[sdlButton];
	if (gotPress)
		gMouseButtonState[sdlButton] = KEYSTATE_HELD;
	return gotPress;
}

Boolean IsCmdQPressed(void)
{
#if __APPLE__
	return gCmdQThisFrame;
#else
	// on non-mac systems, alt-f4 is handled by the system
	return false;
#endif
}

Boolean GetCheatKeyCombo(void)
{
	return (GetKeyState(SDL_SCANCODE_B) && GetKeyState(SDL_SCANCODE_R) && GetKeyState(SDL_SCANCODE_I))
		|| (GetKeyState(SDL_SCANCODE_C) && GetKeyState(SDL_SCANCODE_M) && GetKeyState(SDL_SCANCODE_R));
}

#pragma mark -

/****************************** SDL JOYSTICK FUNCTIONS ********************************/

SDL_Gamepad* TryOpenGamepad(bool showMessage)
{
	int numJoysticks = 0;
	int numJoysticksAlreadyInUse = 0;

	SDL_JoystickID* joysticks = SDL_GetJoysticks(&numJoysticks);
	SDL_Gamepad* newGamepad = NULL;

	for (int i = 0; i < numJoysticks; ++i)
	{
		SDL_JoystickID joystickID = joysticks[i];

		// Usable as an SDL_Gamepad?
		if (!SDL_IsGamepad(joystickID))
		{
			continue;
		}

		// Already in use?
		if (gSDLGamepad && SDL_GetGamepadID(gSDLGamepad) == joystickID)
		{
			numJoysticksAlreadyInUse++;
			continue;
		}

		// Use this one
		newGamepad = SDL_OpenGamepad(joystickID);
		if (newGamepad)
		{
			gSDLGamepad = newGamepad;
			break;
		}
	}

	if (newGamepad)
	{
		// OK
	}
	else if (numJoysticksAlreadyInUse == numJoysticks)
	{
		// No-op; All joysticks already in use (or there might be zero joysticks)
	}
	else
	{
		SDL_Log("%d joysticks found, but none is suitable as an SDL_Gamepad.", numJoysticks);
		if (showMessage)
		{
			char messageBuf[1024];
			SDL_snprintf(messageBuf, sizeof(messageBuf),
						 "The game does not support your controller yet (\"%s\").\n\n"
						 "You can play with the keyboard and mouse instead. Sorry!",
						 SDL_GetJoystickNameForID(joysticks[0]));
			SDL_ShowSimpleMessageBox(
				SDL_MESSAGEBOX_WARNING,
				"Controller not supported",
				messageBuf,
				gSDLWindow);
		}
	}

	SDL_free(joysticks);

	return newGamepad;
}

void Rumble(float strength, uint32_t ms)
{
	if (NULL == gSDLGamepad || !gGamePrefs.gamepadRumble)
		return;

	// TODO: Read global rumble intensity off prefs
	float rumbleIntensityFrac = 1;

	SDL_RumbleGamepad(
		gSDLGamepad,
		(Uint16)(strength * 65535),
		(Uint16)(strength * 65535),
		(Uint32)((float)ms * rumbleIntensityFrac));
}

void OnJoystickRemoved(SDL_JoystickID which)
{
	if (NULL == gSDLGamepad)		// don't care, I didn't open any controller
		return;

	if (which != SDL_GetGamepadID(gSDLGamepad))	// don't care, this isn't the joystick I'm using
		return;

	SDL_Log("Current joystick was removed: %d", which);

	// Nuke reference to this SDL_Gamepad
	SDL_CloseGamepad(gSDLGamepad);
	gSDLGamepad = NULL;

	// Try to open another joystick if any is connected.
	TryOpenGamepad(false);
}

float SnapAngle(float angle, float snap)
{
	if (angle >= -snap && angle <= snap)							// east (-0...0)
		return 0;
	else if (angle >= PI/2 - snap && angle <= PI/2 + snap)			// south
		return PI/2;
	else if (angle >= PI - snap || angle <= -PI + snap)				// west (180...-180)
		return PI;
	else if (angle >= -PI/2 - snap && angle <= -PI/2 + snap)		// north
		return -PI/2;
	else
		return angle;
}

static OGLVector2D GetThumbStickVector(bool rightStick)
{
	Sint16 dxRaw = SDL_GetGamepadAxis(gSDLGamepad, rightStick ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX);
	Sint16 dyRaw = SDL_GetGamepadAxis(gSDLGamepad, rightStick ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY);

	float dx = dxRaw / 32767.0f;
	float dy = dyRaw / 32767.0f;

	float magnitudeSquared = dx*dx + dy*dy;

	if (magnitudeSquared < kJoystickDeadZoneFracSquared)
	{
		return (OGLVector2D) { 0, 0 };
	}
	else
	{
		float magnitude;

		if (magnitudeSquared > 1.0f)
		{
			// Cap magnitude -- what's returned by the controller actually lies within a square
			magnitude = 1.0f;
		}
		else
		{
			magnitude = sqrtf(magnitudeSquared);

			// Avoid magnitude bump when thumbstick is pushed past dead zone:
			// Bring magnitude from [kJoystickDeadZoneFrac, 1.0] to [0.0, 1.0].
			magnitude = (magnitude - kJoystickDeadZoneFrac) / (1.0f - kJoystickDeadZoneFrac);
		}

		float angle = atan2f(dy, dx);

		angle = SnapAngle(angle, kDefaultSnapAngle);

		return (OGLVector2D) { cosf(angle) * magnitude, sinf(angle) * magnitude };
	}
}


#pragma mark -

/****************************** TOUCH CONTROLS ********************************/

// Smoke runs can force the overlay on to render it without a touchscreen:
// OTTO_SMOKE_TOUCH_PREVIEW = stick | floating | arrows | menu
static const char* GetSmokeTouchPreview(void)
{
	static bool checked = false;
	static const char* preview = NULL;
	if (!checked)
	{
		checked = true;
		if (Smoke_IsActive())
		{
			const char* env = SDL_getenv("OTTO_SMOKE_TOUCH_PREVIEW");
			preview = (env && env[0]) ? env : NULL;
		}
	}
	return preview;
}

static TouchConfig GetCurrentTouchConfig(void)
{
	TouchConfig cfg =
	{
		.overlayMode	= gGamePrefs.touchOverlayMode,
		.moveLayout		= gGamePrefs.touchMoveLayout,
		.opacity		= gGamePrefs.touchOpacity,
		.scale			= gGamePrefs.touchScale,
		.cameraSwipe	= gGamePrefs.touchCameraSwipe,
	};

	const char* preview = GetSmokeTouchPreview();
	if (preview)
	{
		cfg.overlayMode = kTouchOverlayMode_Auto;
		if (0 == SDL_strcmp(preview, "floating"))
			cfg.moveLayout = kTouchMoveLayout_FloatingStick;
		else if (0 == SDL_strcmp(preview, "arrows"))
			cfg.moveLayout = kTouchMoveLayout_DPad;
		else if (0 == SDL_strcmp(preview, "stick"))
			cfg.moveLayout = kTouchMoveLayout_FixedStick;
	}

	return cfg;
}

static TouchContext GetCurrentTouchContext(void)
{
	const char* preview = GetSmokeTouchPreview();
	if (preview && 0 == SDL_strcmp(preview, "menu"))
		return kTouchContext_Menu;

	if (gIsInGame && !gGamePaused && !IsMenuActive())
		return kTouchContext_Gameplay;

	return kTouchContext_Menu;
}

static TouchSafeInsets GetTouchSafeInsets(void)
{
	TouchSafeInsets insets = {0};
	if (!gSDLWindow)
		return insets;

	int winW = 0;
	int winH = 0;
	SDL_Rect safe = {0};
	if (SDL_GetWindowSize(gSDLWindow, &winW, &winH) && winW > 0 && winH > 0
		&& SDL_GetWindowSafeArea(gSDLWindow, &safe) && safe.w > 0 && safe.h > 0)
	{
		insets.left		= (float) safe.x / winW;
		insets.top		= (float) safe.y / winH;
		insets.right	= (float) (winW - (safe.x + safe.w)) / winW;
		insets.bottom	= (float) (winH - (safe.y + safe.h)) / winH;
	}
	return insets;
}

static void RefreshTouchLayout(void)
{
	float lw = g2DLogicalWidth;
	float lh = g2DLogicalHeight;
	TouchSafeInsets insets = GetTouchSafeInsets();
	TouchContext context = GetCurrentTouchContext();
	TouchConfig cfg = GetCurrentTouchConfig();

	if (gTouchLayoutValid
		&& lw == gTouchLayoutLastW
		&& lh == gTouchLayoutLastH
		&& 0 == SDL_memcmp(&insets, &gTouchLayoutLastInsets, sizeof(insets))
		&& context == gTouchLayoutLastContext
		&& cfg.overlayMode == gTouchLayoutLastConfig.overlayMode
		&& cfg.moveLayout == gTouchLayoutLastConfig.moveLayout
		&& cfg.opacity == gTouchLayoutLastConfig.opacity
		&& cfg.scale == gTouchLayoutLastConfig.scale
		&& cfg.cameraSwipe == gTouchLayoutLastConfig.cameraSwipe)
	{
		return;
	}

	TouchControls_ComputeLayout(lw, lh, &insets, context, &cfg, &gTouchLayout);
	gTouchLayoutLastW = lw;
	gTouchLayoutLastH = lh;
	gTouchLayoutLastInsets = insets;
	gTouchLayoutLastContext = context;
	gTouchLayoutLastConfig = cfg;
	gTouchLayoutValid = true;
}

Boolean IsTouchControlsVisible(void)
{
#if defined(__TVOS__)
	return false;					// the Siri Remote is an indirect touch surface
#else
	if (GetSmokeTouchPreview())
		return true;

	if (gGamePrefs.touchOverlayMode == kTouchOverlayMode_Off
		&& GetCurrentTouchContext() != kTouchContext_Menu)
	{
		return false;
	}

	return gTouchState.visible;
#endif
}

Boolean IsTouchGameplayOverlayVisible(void)
{
	return IsTouchControlsVisible() && GetCurrentTouchContext() == kTouchContext_Gameplay;
}

void HideTouchControls(void)
{
	TouchControls_Hide(&gTouchState);
}

Boolean ConsumeTouchMenuTap(float* x, float* y)
{
	return TouchControls_ConsumePointerTap(&gTouchState, x, y);
}

Boolean ConsumePendingBackgroundPause(void)
{
	if (!gBackgroundPausePending)
		return false;
	gBackgroundPausePending = false;
	return true;
}

static void HandleTouchEvent(const SDL_Event* event)
{
#if defined(__TVOS__)
	(void) event;
#else
	SDL_TouchID touchID = event->tfinger.touchID;

	// A resize or safe-area change earlier in this batch invalidates the layout;
	// rebuild it so this touch is hit-tested (and can become a menu tap) now.
	if (!gTouchLayoutValid)
		RefreshTouchLayout();

	switch (event->type)
	{
		case SDL_EVENT_FINGER_DOWN:
		{
			SDL_TouchDeviceType type = SDL_GetTouchDeviceType(touchID);
			const char* name = SDL_GetTouchDeviceName(touchID);
			TouchConfig cfg = GetCurrentTouchConfig();
			bool wasVisible = gTouchState.visible;

			if (TouchControls_HandleFingerDown(&gTouchState, &cfg, gTouchLayoutValid ? &gTouchLayout : NULL,
											   touchID, type, name, event->tfinger.fingerID,
											   event->tfinger.x, event->tfinger.y))
			{
				gUserPrefersGamepad = false;
				if (!wasVisible)
					SDL_Log("Touch overlay shown: touchID=%llu type=%d name='%s'", (unsigned long long) touchID, (int) type, name ? name : "");
			}
			else
			{
				static SDL_TouchID lastRejected = 0;
				if (touchID != lastRejected)
				{
					lastRejected = touchID;
					SDL_Log("Touch ignored: touchID=%llu type=%d name='%s' mode=%d", (unsigned long long) touchID, (int) type, name ? name : "", (int) cfg.overlayMode);
				}
			}
			break;
		}

		case SDL_EVENT_FINGER_MOTION:
			TouchControls_HandleFingerMotion(&gTouchState, gTouchLayoutValid ? &gTouchLayout : NULL,
											 touchID, SDL_GetTouchDeviceType(touchID), SDL_GetTouchDeviceName(touchID),
											 event->tfinger.fingerID, event->tfinger.x, event->tfinger.y);
			break;

		case SDL_EVENT_FINGER_UP:
			TouchControls_HandleFingerUp(&gTouchState, touchID, event->tfinger.fingerID);
			break;

		case SDL_EVENT_FINGER_CANCELED:
			TouchControls_HandleFingerCanceled(&gTouchState, touchID, event->tfinger.fingerID);
			break;

		default:
			break;
	}
#endif
}

// Drop fingers SDL no longer reports (OS gestures can swallow a FINGER_UP).
static void PruneGhostTouchFingers(void)
{
#if !defined(__TVOS__)
	if (!gTouchState.visible)
		return;

	bool anyActive = false;
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
		anyActive |= gTouchState.fingers[i].active;
	if (!anyActive)
		return;

	TouchLiveFinger live[TOUCH_MAX_FINGERS * 2];
	int numLive = 0;

	int numDevices = 0;
	SDL_TouchID* devices = SDL_GetTouchDevices(&numDevices);
	if (devices)
	{
		for (int d = 0; d < numDevices; d++)
		{
			SDL_TouchID touchID = devices[d];
			if (!TouchControls_IsDirectTouchDeviceAllowed(touchID, SDL_GetTouchDeviceType(touchID), SDL_GetTouchDeviceName(touchID)))
				continue;

			int numFingers = 0;
			SDL_Finger** fingers = SDL_GetTouchFingers(touchID, &numFingers);
			if (!fingers)
				continue;

			for (int f = 0; f < numFingers && numLive < (int) SDL_arraysize(live); f++)
			{
				live[numLive].touchId = touchID;
				live[numLive].fingerId = fingers[f]->id;
				numLive++;
			}
			SDL_free(fingers);
		}
		SDL_free(devices);
	}

	// ~10 frames of grace for transient drops.
	TouchControls_PruneMissingFingers(&gTouchState, live, numLive, 10);
#endif
}

static void ComputeTouchNeeds(bool needs[NUM_CONTROL_NEEDS])
{
	SDL_memset(needs, 0, sizeof(bool) * NUM_CONTROL_NEEDS);

	if (!IsTouchControlsVisible())
		return;

	const TouchOutputState* out = &gTouchState.output;

	if (gTouchLayout.context == kTouchContext_Gameplay)
	{
		needs[kNeed_Jump]			= out->jump;
		needs[kNeed_Shoot]			= out->shoot;
		needs[kNeed_PunchPickup]	= out->punch;
		needs[kNeed_PrevWeapon]		= out->prevWeapon;
		needs[kNeed_NextWeapon]		= out->nextWeapon;
		needs[kNeed_CameraMode]		= out->camera;
		needs[kNeed_UIPause]		= out->pause;
	}
	else
	{
		// The same arrows drive menus and the high score name entry.
		needs[kNeed_UIUp]		= needs[kNeed_TextEntry_CharPP]	= out->uiUp;
		needs[kNeed_UIDown]		= needs[kNeed_TextEntry_CharMM]	= out->uiDown;
		needs[kNeed_UILeft]		= needs[kNeed_TextEntry_Left]	= out->uiLeft;
		needs[kNeed_UIRight]	= needs[kNeed_TextEntry_Right]	= out->uiRight;
		needs[kNeed_UIConfirm]	= needs[kNeed_TextEntry_Done]	= out->uiConfirm;
		needs[kNeed_UIBack]		= needs[kNeed_TextEntry_Bksp]	= out->uiBack;
		needs[kNeed_Jump]		= out->uiConfirm;				// holding OK fast-forwards the bonus tally
	}
}

/********************** APP LIFECYCLE **********************/
//
// On Android these arrive on the UI thread, so only touch thread-safe state here
// and let the game thread act on gAppWentToBackground in UpdateInput.
//

static bool SDLCALL HandleAppLifecycleEvent(void* userdata, SDL_Event* event)
{
	(void) userdata;

	switch (event->type)
	{
		case SDL_EVENT_WILL_ENTER_BACKGROUND:
		case SDL_EVENT_DID_ENTER_BACKGROUND:
			OGL_OnAppWillEnterBackground();
			SDL_SetAtomicInt(&gAppWentToBackground, 1);
			break;

		case SDL_EVENT_DID_ENTER_FOREGROUND:
			OGL_OnAppDidEnterForeground();
			break;

		default:
			break;
	}

	return true;
}

void InstallInputEventWatch(void)
{
	// Remove-then-add is idempotent and survives an SDL_Quit/SDL_Init cycle,
	// which can happen when Android reuses the process.
	SDL_RemoveEventWatch(HandleAppLifecycleEvent, NULL);
	if (!SDL_AddEventWatch(HandleAppLifecycleEvent, NULL))
		SDL_Log("Could not install the app lifecycle event watch: %s", SDL_GetError());
}

static void ProcessLifecycleFlags(void)
{
	if (SDL_SetAtomicInt(&gAppWentToBackground, 0))
	{
		TouchControls_ClearFingers(&gTouchState);

		// Come back to a paused game rather than mid-fight; this also gives
		// touch-only players with the overlay turned off a way into the pause menu.
		if (gIsInGame && !gGamePaused)
			gBackgroundPausePending = true;
	}
}

/********************** DRAW TOUCH CONTROLS **********************/

static void DrawTouchSprite(int group, int type, float cx, float cy, float size)
{
	MOMaterialObject* mo = gSpriteGroupList[group][type].materialObject;

	// The touch group outlives screen changes. Its textures stay valid because the
	// game keeps one GL context for its whole run; just follow the current view.
	if (group == SPRITE_GROUP_TOUCH)
		mo->objectData.setupInfo = gGameViewInfoPtr;

	MO_DrawMaterial(mo);

	float aspect = (float) mo->objectData.height / (float) mo->objectData.width;
	float hw = size * 0.5f;
	float hh = size * aspect * 0.5f;

	glBegin(GL_QUADS);
	glTexCoord2f(0, 0);	glVertex2f(cx - hw, cy - hh);
	glTexCoord2f(1, 0);	glVertex2f(cx + hw, cy - hh);
	glTexCoord2f(1, 1);	glVertex2f(cx + hw, cy + hh);
	glTexCoord2f(0, 1);	glVertex2f(cx - hw, cy + hh);
	glEnd();
}

static bool GetShootButtonWeapon(int* outWeaponType)
{
	if (!gIsInGame
		|| gLevelNum == LEVEL_NUM_SAUCER
		|| !gSpriteGroupList[SPRITE_GROUP_INFOBAR])
	{
		return false;
	}

	int type = gPlayerInfo.currentWeaponType;
	if (type < 0 || type >= NUM_WEAPON_TYPES)
		return false;

	*outWeaponType = type;
	return true;
}

void DrawTouchControls(void)
{
	if (!IsTouchControlsVisible())
		return;

	if (!gTouchLayoutValid)
		RefreshTouchLayout();

	if (!gSpriteGroupList[SPRITE_GROUP_TOUCH])
		LoadSpriteGroup(SPRITE_GROUP_TOUCH, TOUCH_SObjType_COUNT, "touch");

	OGL_PushState();

	SetInfobarSpriteState(true);					// 2D ortho centered on the screen, no lighting or depth
	glDisable(GL_FOG);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	const uint8_t opacity = gGamePrefs.touchOpacity;
	const float fade = gGammaFadeFrac;				// fade along with the scene
	const OGLColorRGB idleTint = {0.92f, 0.94f, 0.92f};
	const OGLColorRGB pressedTint = {1.0f, 1.0f, 1.0f};

			/* MOVEMENT STICK */

	if (gTouchLayout.stick.enabled)
	{
		const TouchStickSpec* st = &gTouchLayout.stick;
		const bool active = gTouchState.stickFingerActive;
		float baseX = (st->floating && active) ? gTouchState.stickAnchorX : st->restX;
		float baseY = (st->floating && active) ? gTouchState.stickAnchorY : st->restY;

		float alpha = TouchControls_GetOpacityAlpha(opacity, active);
		if (st->floating && !active)
			alpha *= 0.55f;								// a ghost of where the stick will appear

		gGlobalTransparency = alpha * fade;
		gGlobalColorFilter = active ? pressedTint : idleTint;
		DrawTouchSprite(SPRITE_GROUP_TOUCH, TOUCH_SObjType_StickBase, baseX, baseY, st->ringDiameter);
		DrawTouchSprite(SPRITE_GROUP_TOUCH, TOUCH_SObjType_StickNub,
						baseX + gTouchState.stickX * st->maxTravel,
						baseY + gTouchState.stickY * st->maxTravel,
						st->nubDiameter * (active ? 0.94f : 1.0f));
	}

			/* BUTTONS */

	for (int i = 0; i < gTouchLayout.numButtons; i++)
	{
		const TouchButtonSpec* btn = &gTouchLayout.buttons[i];
		bool pressed = btn->control > kTouchControl_None && btn->control < NUM_TOUCH_CONTROLS
					   && gTouchState.controlPressed[btn->control];

		float alpha = TouchControls_GetOpacityAlpha(opacity, pressed) * fade;
		float size = btn->diameter * (pressed ? 0.92f : 1.0f);

		gGlobalTransparency = alpha;
		gGlobalColorFilter = pressed ? pressedTint : idleTint;

		int weaponType;
		if (btn->control == kTouchControl_Shoot && GetShootButtonWeapon(&weaponType))
		{
			// Show the weapon that will fire, just like the infobar's selection.
			DrawTouchSprite(SPRITE_GROUP_TOUCH, TOUCH_SObjType_Blank, btn->cx, btn->cy, size);

			glBlendFunc(GL_SRC_ALPHA, GL_ONE);
			gGlobalTransparency = alpha * 0.8f;
			DrawTouchSprite(SPRITE_GROUP_INFOBAR, INFOBAR_SObjType_PulseGunGlow + weaponType, btn->cx, btn->cy, size * 0.62f);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

			gGlobalTransparency = alpha;
			DrawTouchSprite(SPRITE_GROUP_INFOBAR, INFOBAR_SObjType_PulseGun + weaponType, btn->cx, btn->cy, size * 0.58f);
		}
		else
		{
			DrawTouchSprite(SPRITE_GROUP_TOUCH, btn->spriteId, btn->cx, btn->cy, size);
		}
	}

	gGlobalColorFilter = (OGLColorRGB) {1, 1, 1};
	gGlobalTransparency = 1.0f;
	gGlobalMaterialFlags = 0;

	OGL_PopState();
}
