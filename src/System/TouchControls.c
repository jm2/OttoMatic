//
// TouchControls.c
// Layout, direct-touch filtering and the finger state machine for Otto Matic's
// context-aware touch overlay. No GL or window state lives here; Input.c feeds
// SDL events in and turns the output into input needs, and renders the layout.
//

#include "touch_controls.h"
#include "sobjtypes.h"
#include <ctype.h>
#include <math.h>
#include <string.h>

static float ClampFloat(float v, float lo, float hi)
{
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

static bool ContainsCaseInsensitive(const char *haystack, const char *needle)
{
	if (!haystack || !needle || !needle[0])
		return false;
	for (const char *h = haystack; *h; h++)
	{
		const char *p = h;
		const char *q = needle;
		while (*p && *q && tolower((unsigned char)*p) == tolower((unsigned char)*q))
		{
			p++;
			q++;
		}
		if (*q == '\0')
			return true;
	}
	return false;
}

static bool EqualsCaseInsensitive(const char *a, const char *b)
{
	if (!a || !b)
		return false;
	while (*a && *b)
	{
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return false;
		a++;
		b++;
	}
	return *a == '\0' && *b == '\0';
}

static bool ContainsWordCaseInsensitive(const char *haystack, const char *word)
{
	if (!haystack || !word || !word[0])
		return false;
	size_t wlen = strlen(word);
	for (const char *h = haystack; *h; h++)
	{
		bool startBoundary = (h == haystack) || !isalnum((unsigned char)h[-1]);
		if (!startBoundary)
			continue;
		size_t i = 0;
		while (i < wlen && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)word[i]))
			i++;
		if (i == wlen && (!h[i] || !isalnum((unsigned char)h[i])))
			return true;
	}
	return false;
}

/******************************************************************************/

void TouchControls_Reset(TouchControllerState *state)
{
	if (!state)
		return;
	memset(state, 0, sizeof(*state));
}

static void ReleaseStick(TouchControllerState *state)
{
	state->stickFingerActive = false;
	state->stickTouchId = 0;
	state->stickFingerId = 0;
}

static void ReleaseSwipe(TouchControllerState *state)
{
	state->swipeFingerActive = false;
	state->swipeTouchId = 0;
	state->swipeFingerId = 0;
}

void TouchControls_ClearFingers(TouchControllerState *state)
{
	if (!state)
		return;
	ReleaseStick(state);
	ReleaseSwipe(state);
	state->stickX = 0.0f;
	state->stickY = 0.0f;
	state->pendingSwipeDX = 0.0f;
	state->pointerTapPending = false;
	memset(state->fingers, 0, sizeof(state->fingers));
	memset(state->controlPressed, 0, sizeof(state->controlPressed));
	memset(state->latchedControlPressed, 0, sizeof(state->latchedControlPressed));
	memset(&state->output, 0, sizeof(state->output));
}

void TouchControls_Hide(TouchControllerState *state)
{
	if (!state)
		return;
	state->visible = false;
	state->freshTapPending = false;
	state->mouseMotionAccum = 0.0f;
	TouchControls_ClearFingers(state);
}

bool TouchControls_IsDirectTouchDeviceAllowed(SDL_TouchID touchID,
											  SDL_TouchDeviceType deviceType,
											  const char *deviceName)
{
	if (touchID == 0 || touchID == SDL_MOUSE_TOUCHID || touchID == SDL_PEN_TOUCHID)
		return false;

	// Trackpads (laptops, Magic Keyboard) and controller touch surfaces are indirect.
	if (deviceType != SDL_TOUCH_DEVICE_DIRECT)
		return false;

	// Belt and braces for drivers that misreport controllers, trackpads or pens as
	// direct touch. Do NOT block "virtual" (Wayland names wl_touch "Virtual core
	// touch") or "wacom" (2-in-1 laptops use Wacom finger digitizers).
	if (deviceName && deviceName[0] != '\0')
	{
		if (EqualsCaseInsensitive(deviceName, "pen") || EqualsCaseInsensitive(deviceName, "pen_input"))
			return false;

		static const char *const kBlockedSubstrings[] =
		{
			"touchpad", "trackpad", "clickpad", "steam", "valve", "dualsense",
			"dualshock", "playstation", "wireless controller", "game controller",
			"pro controller", "xbox", "gamepad", "joystick", "stylus", "eraser",
			"mouse", "intuos", "bamboo",
		};
		for (size_t i = 0; i < sizeof(kBlockedSubstrings) / sizeof(kBlockedSubstrings[0]); i++)
		{
			if (ContainsCaseInsensitive(deviceName, kBlockedSubstrings[i]))
				return false;
		}

		// Reject standalone pen nodes ("Wacom HID 5266 Pen") but keep combo
		// screens whose finger node is "... Pen and multitouch sensor Finger".
		if (ContainsWordCaseInsensitive(deviceName, "pen") && !ContainsWordCaseInsensitive(deviceName, "finger"))
			return false;
	}

	return true;
}

float TouchControls_GetOpacityAlpha(uint8_t opacityLevel, bool pressed)
{
	switch (opacityLevel)
	{
		case kTouchOpacity_Low:		return pressed ? 0.85f : 0.40f;
		case kTouchOpacity_High:	return pressed ? 1.00f : 0.82f;
		case kTouchOpacity_Medium:
		default:					return pressed ? 0.94f : 0.60f;
	}
}

float TouchControls_GetScaleMultiplier(uint8_t scaleLevel)
{
	switch (scaleLevel)
	{
		case kTouchScale_Small:		return 0.85f;
		case kTouchScale_Large:		return 1.15f;
		case kTouchScale_Medium:
		default:					return 1.00f;
	}
}

uint8_t TouchControls_ResolveDefaultScale(bool isMobilePlatform, bool isTabletOrDesktopFormFactor)
{
	if (isMobilePlatform && !isTabletOrDesktopFormFactor)
		return kTouchScale_Large;
	return kTouchScale_Medium;
}

uint8_t TouchControls_GetDefaultScale(void)
{
#if defined(__ANDROID__)
	bool largeScreen = SDL_IsTablet() || SDL_IsChromebook() || SDL_IsDeXMode();
	return TouchControls_ResolveDefaultScale(true, largeScreen);
#elif defined(__IOS__)
	return TouchControls_ResolveDefaultScale(true, SDL_IsTablet());
#else
	return TouchControls_ResolveDefaultScale(false, true);
#endif
}

// Radial dead zone, gentle response near the center and a slight snap to the
// four cardinal directions so walking in a straight line takes no effort.
static void ApplyStickResponse(float x, float y, float *outX, float *outY)
{
	const float kDeadZone = 0.12f;
	const float kSnap = 0.105f;			// ~6 degrees

	float mag = sqrtf(x * x + y * y);
	if (mag <= kDeadZone)
	{
		*outX = 0.0f;
		*outY = 0.0f;
		return;
	}

	float m = (mag - kDeadZone) / (1.0f - kDeadZone);
	if (m > 1.0f)
		m = 1.0f;
	m = m * (0.45f + 0.55f * m);

	// Snap near-cardinal pushes onto the axis exactly, so running straight
	// ahead doesn't drift sideways.
	float angle = atan2f(y, x);
	const float kPi = 3.14159265f;
	static const float kCardinalX[5] = { -1.0f, 0.0f, 1.0f, 0.0f, -1.0f };
	static const float kCardinalY[5] = { 0.0f, -1.0f, 0.0f, 1.0f, 0.0f };
	for (int k = -2; k <= 2; k++)
	{
		if (fabsf(angle - k * (kPi * 0.5f)) <= kSnap)
		{
			*outX = kCardinalX[k + 2] * m;
			*outY = kCardinalY[k + 2] * m;
			return;
		}
	}

	*outX = cosf(angle) * m;
	*outY = sinf(angle) * m;
}

static void AddButton(TouchLayout *layout, TouchControlId control, int spriteId,
					  float cx, float cy, float diameter, float hitScale)
{
	if (layout->numButtons >= TOUCH_MAX_LAYOUT_BUTTONS)
		return;
	TouchButtonSpec *b = &layout->buttons[layout->numButtons++];
	b->control = control;
	b->spriteId = spriteId;
	b->cx = cx;
	b->cy = cy;
	b->diameter = diameter;
	b->hitRadius = diameter * 0.5f * hitScale;
}

static void AddDPad(TouchLayout *layout, float cx, float cy, float offset, float size)
{
	AddButton(layout, kTouchControl_DirUp,		TOUCH_SObjType_DirUp,		cx, cy - offset, size, 1.15f);
	AddButton(layout, kTouchControl_DirDown,	TOUCH_SObjType_DirDown,		cx, cy + offset, size, 1.15f);
	AddButton(layout, kTouchControl_DirLeft,	TOUCH_SObjType_DirLeft,		cx - offset, cy, size, 1.15f);
	AddButton(layout, kTouchControl_DirRight,	TOUCH_SObjType_DirRight,	cx + offset, cy, size, 1.15f);
}

void TouchControls_ComputeLayout(float logicalWidth, float logicalHeight,
								 const TouchSafeInsets *insets,
								 TouchContext context,
								 const TouchConfig *config,
								 TouchLayout *outLayout)
{
	if (!outLayout)
		return;
	memset(outLayout, 0, sizeof(*outLayout));

	float lw = logicalWidth > 1.0f ? logicalWidth : 640.0f;
	float lh = logicalHeight > 1.0f ? logicalHeight : 480.0f;

	float inLeft	= insets ? ClampFloat(insets->left, 0.0f, 0.40f) : 0.0f;
	float inRight	= insets ? ClampFloat(insets->right, 0.0f, 0.40f) : 0.0f;
	float inTop		= insets ? ClampFloat(insets->top, 0.0f, 0.40f) : 0.0f;
	float inBottom	= insets ? ClampFloat(insets->bottom, 0.0f, 0.40f) : 0.0f;

	// Safe rectangle in centered logical coordinates, inset by the OS safe area
	// (notches, home indicator) plus a little breathing room.
	const float padX = 8.0f;
	const float padTop = 8.0f;
	const float padBottom = 14.0f;
	float safeLeft		= -lw * 0.5f + lw * inLeft + padX;
	float safeRight		=  lw * 0.5f - lw * inRight - padX;
	float safeTop		= -lh * 0.5f + lh * inTop + padTop;
	float safeBottom	=  lh * 0.5f - lh * inBottom - padBottom;

	if (safeRight <= safeLeft + 100.0f)
	{
		safeLeft = -lw * 0.5f + 8.0f;
		safeRight = lw * 0.5f - 8.0f;
	}
	if (safeBottom <= safeTop + 100.0f)
	{
		safeTop = -lh * 0.5f + 8.0f;
		safeBottom = lh * 0.5f - 8.0f;
	}

	float s = TouchControls_GetScaleMultiplier(config ? config->scale : kTouchScale_Medium);

	// Keep the two thumb clusters from colliding on narrow 4:3 screens at Large size.
	float usableW = safeRight - safeLeft;
	float maxScaleForWidth = usableW / 540.0f;
	if (maxScaleForWidth < s)
		s = ClampFloat(maxScaleForWidth, 0.65f, s);

	outLayout->context = context;
	outLayout->logicalWidth = lw;
	outLayout->logicalHeight = lh;
	outLayout->safeLeft = safeLeft;
	outLayout->safeRight = safeRight;
	outLayout->safeTop = safeTop;
	outLayout->safeBottom = safeBottom;

	if (context == kTouchContext_Menu)
	{
		// D-pad hugging the lower-left corner; OK and Back hugging the lower right.
		AddDPad(outLayout, safeLeft + 82.0f * s, safeBottom - 84.0f * s, 54.0f * s, 56.0f * s);

		float actionSize = 76.0f * s;
		float actionY = safeBottom - 54.0f * s;
		AddButton(outLayout, kTouchControl_MenuConfirm, TOUCH_SObjType_Confirm, safeRight - 40.0f * s, actionY, actionSize, 1.12f);
		AddButton(outLayout, kTouchControl_MenuBack, TOUCH_SObjType_Back, safeRight - 130.0f * s, actionY, actionSize, 1.12f);
		return;
	}

	uint8_t moveLayout = config ? config->moveLayout : kTouchMoveLayout_FixedStick;

	// Left edge: Pause and camera re-center, stacked clear of the health gauges
	// and of the movement thumb.
	float utilX = safeLeft + 30.0f * s;
	float utilSize = 54.0f * s;
	float pauseY = safeTop + 128.0f * s;
	float cameraY = safeTop + 192.0f * s;
	AddButton(outLayout, kTouchControl_Pause, TOUCH_SObjType_Pause, utilX, pauseY, utilSize, 1.14f);
	AddButton(outLayout, kTouchControl_Camera, TOUCH_SObjType_Camera, utilX, cameraY, utilSize, 1.14f);

	// Lower left: movement.
	if (moveLayout == kTouchMoveLayout_DPad)
	{
		AddDPad(outLayout, safeLeft + 86.0f * s, safeBottom - 96.0f * s, 56.0f * s, 60.0f * s);
	}
	else
	{
		TouchStickSpec *st = &outLayout->stick;
		st->enabled = true;
		st->floating = (moveLayout == kTouchMoveLayout_FloatingStick);
		st->ringDiameter = 132.0f * s;
		st->nubDiameter = 70.0f * s;
		st->maxTravel = 48.0f * s;
		st->inputTravel = 70.0f * s;			// a wider thumb throw than the nub's travel keeps fine control easy
		st->restX = safeLeft + st->inputTravel + 26.0f * s;
		st->restY = safeBottom - 96.0f * s;
		st->claimRadius = 100.0f * s;
		st->zoneMinX = safeLeft + st->ringDiameter * 0.45f;
		st->zoneMaxX = -lw * 0.04f;
		if (st->zoneMaxX < st->zoneMinX + 40.0f)
			st->zoneMaxX = st->zoneMinX + 40.0f;
		st->zoneMinY = cameraY + utilSize * 0.5f + 20.0f * s;
		st->zoneMaxY = safeBottom - st->ringDiameter * 0.45f;
		if (st->zoneMaxY < st->zoneMinY + 20.0f)
			st->zoneMinY = st->zoneMaxY - 20.0f;
	}

	// Lower right: the thumb arc. Jump in the corner, Shoot beside it (drawn with
	// the current weapon's icon), Punch/Pick Up above, weapon cycling above Shoot.
	AddButton(outLayout, kTouchControl_Jump,		TOUCH_SObjType_Jump,		safeRight -  48.0f * s, safeBottom -  54.0f * s, 88.0f * s, 1.12f);
	AddButton(outLayout, kTouchControl_Shoot,		TOUCH_SObjType_Shoot,		safeRight - 146.0f * s, safeBottom -  42.0f * s, 78.0f * s, 1.12f);
	AddButton(outLayout, kTouchControl_Punch,		TOUCH_SObjType_Punch,		safeRight -  58.0f * s, safeBottom - 152.0f * s, 70.0f * s, 1.12f);
	AddButton(outLayout, kTouchControl_PrevWeapon,	TOUCH_SObjType_PrevWeapon,	safeRight - 206.0f * s, safeBottom - 128.0f * s, 50.0f * s, 1.14f);
	AddButton(outLayout, kTouchControl_NextWeapon,	TOUCH_SObjType_NextWeapon,	safeRight - 146.0f * s, safeBottom - 128.0f * s, 50.0f * s, 1.14f);

	// Whatever is left of the right half swivels the camera.
	if (!config || config->cameraSwipe)
	{
		outLayout->swipe.enabled = true;
		outLayout->swipe.minX = 0.0f;
		outLayout->swipe.maxX = lw * 0.5f;
		outLayout->swipe.minY = -lh * 0.5f;
		outLayout->swipe.maxY = lh * 0.5f;
	}
}

/******************************************************************************/

static void NormToLogical(const TouchLayout *layout, float normX, float normY, float *outLx, float *outLy)
{
	*outLx = (normX - 0.5f) * layout->logicalWidth;
	*outLy = (normY - 0.5f) * layout->logicalHeight;
}

static TouchControlId HitTestButton(const TouchLayout *layout, float lx, float ly)
{
	int best = -1;
	float bestDistSq = 1e30f;
	for (int b = 0; b < layout->numButtons; b++)
	{
		const TouchButtonSpec *btn = &layout->buttons[b];
		float dx = lx - btn->cx;
		float dy = ly - btn->cy;
		float distSq = dx * dx + dy * dy;
		if (distSq <= btn->hitRadius * btn->hitRadius && distSq < bestDistSq)
		{
			bestDistSq = distSq;
			best = b;
		}
	}
	if (best >= 0)
	{
		TouchControlId ctrl = layout->buttons[best].control;
		if (ctrl > kTouchControl_None && ctrl < NUM_TOUCH_CONTROLS)
			return ctrl;
	}
	return kTouchControl_None;
}

static bool IsStickFinger(const TouchControllerState *state, SDL_TouchID touchID, SDL_FingerID fingerID)
{
	return state->stickFingerActive && state->stickTouchId == touchID && state->stickFingerId == fingerID;
}

static bool IsSwipeFinger(const TouchControllerState *state, SDL_TouchID touchID, SDL_FingerID fingerID)
{
	return state->swipeFingerActive && state->swipeTouchId == touchID && state->swipeFingerId == fingerID;
}

static bool TryClaimStick(TouchControllerState *state, const TouchLayout *layout,
						  SDL_TouchID touchID, SDL_FingerID fingerID, float lx, float ly)
{
	if (!layout || !layout->stick.enabled || state->stickFingerActive)
		return false;

	const TouchStickSpec *st = &layout->stick;
	if (st->floating)
	{
		if (lx <= st->zoneMaxX && ly >= st->zoneMinY - 30.0f)
		{
			state->stickFingerActive = true;
			state->stickTouchId = touchID;
			state->stickFingerId = fingerID;
			state->stickAnchorX = ClampFloat(lx, st->zoneMinX, st->zoneMaxX);
			state->stickAnchorY = ClampFloat(ly, st->zoneMinY, st->zoneMaxY);
			return true;
		}
		return false;
	}

	float dx = lx - st->restX;
	float dy = ly - st->restY;
	if (dx * dx + dy * dy <= st->claimRadius * st->claimRadius)
	{
		state->stickFingerActive = true;
		state->stickTouchId = touchID;
		state->stickFingerId = fingerID;
		state->stickAnchorX = st->restX;
		state->stickAnchorY = st->restY;
		return true;
	}
	return false;
}

static bool TryClaimSwipe(TouchControllerState *state, const TouchLayout *layout,
						  SDL_TouchID touchID, SDL_FingerID fingerID, float lx, float ly)
{
	if (!layout || !layout->swipe.enabled || state->swipeFingerActive)
		return false;

	const TouchSwipeZone *z = &layout->swipe;
	if (lx < z->minX || lx > z->maxX || ly < z->minY || ly > z->maxY)
		return false;

	state->swipeFingerActive = true;
	state->swipeTouchId = touchID;
	state->swipeFingerId = fingerID;
	state->swipeLastX = lx;
	return true;
}

static TouchFingerSlot *FindFinger(TouchControllerState *state, SDL_TouchID touchID, SDL_FingerID fingerID)
{
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (state->fingers[i].active && state->fingers[i].touchId == touchID && state->fingers[i].id == fingerID)
			return &state->fingers[i];
	}
	return NULL;
}

bool TouchControls_HandleFingerDown(TouchControllerState *state,
									const TouchConfig *config,
									const TouchLayout *layout,
									SDL_TouchID touchID,
									SDL_TouchDeviceType deviceType,
									const char *deviceName,
									SDL_FingerID fingerID,
									float normX, float normY)
{
	if (!state)
		return false;

	// Off mode suppresses the gameplay overlay but keeps menu touches live, so a
	// touch-only phone can never be stranded without a way back to Settings.
	if (config && config->overlayMode == kTouchOverlayMode_Off && (!layout || layout->context != kTouchContext_Menu))
		return false;

	if (!TouchControls_IsDirectTouchDeviceAllowed(touchID, deviceType, deviceName))
		return false;

	bool wasVisible = state->visible;

	// A touch in a new context (say, gameplay right after Resume) belongs to that
	// context: drop the old context's fingers now, before this one is claimed, or
	// the next evaluation would see the switch and drop this finger too.
	if (wasVisible && layout && state->lastContext != layout->context)
		TouchControls_ClearFingers(state);
	if (layout)
		state->lastContext = layout->context;

	state->visible = true;
	state->freshTapPending = true;
	state->mouseMotionAccum = 0.0f;

	TouchFingerSlot *slot = FindFinger(state, touchID, fingerID);
	if (!slot)
	{
		for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
		{
			if (!state->fingers[i].active)
			{
				slot = &state->fingers[i];
				break;
			}
		}
	}
	if (!slot)
		return true;

	memset(slot, 0, sizeof(*slot));
	slot->touchId = touchID;
	slot->id = fingerID;
	slot->normX = normX;
	slot->normY = normY;
	slot->active = true;
	slot->showOnly = !wasVisible;

	if (!layout)
		return true;

	float lx = 0.0f, ly = 0.0f;
	NormToLogical(layout, normX, normY, &lx, &ly);
	slot->downX = slot->lastX = lx;
	slot->downY = slot->lastY = ly;

	// Buttons win over the stick and swipe areas, so a thumb that lands on a
	// button never also drags the stick or the camera.
	TouchControlId ctrl = HitTestButton(layout, lx, ly);
	if (ctrl != kTouchControl_None)
	{
		// Latch the press so a FINGER_DOWN + FINGER_UP within one frame still
		// registers -- unless this touch merely revealed the hidden overlay.
		if (!slot->showOnly)
			state->latchedControlPressed[ctrl] = true;
		return true;
	}

	if (layout->context == kTouchContext_Menu)
	{
		// Menus are tapped directly, whether or not the overlay was showing.
		slot->tapCandidate = true;
		return true;
	}

	if (IsStickFinger(state, touchID, fingerID) || TryClaimStick(state, layout, touchID, fingerID, lx, ly))
	{
		slot->showOnly = false;				// moving immediately on the revealing touch is desirable
		return true;
	}

	if (TryClaimSwipe(state, layout, touchID, fingerID, lx, ly))
		slot->showOnly = false;				// so is swiveling the camera

	return true;
}

void TouchControls_HandleFingerMotion(TouchControllerState *state,
									  const TouchLayout *layout,
									  SDL_TouchID touchID,
									  SDL_TouchDeviceType deviceType,
									  const char *deviceName,
									  SDL_FingerID fingerID,
									  float normX, float normY)
{
	// Motion NEVER shows a hidden overlay.
	if (!state || !state->visible)
		return;
	if (!TouchControls_IsDirectTouchDeviceAllowed(touchID, deviceType, deviceName))
		return;

	TouchFingerSlot *slot = FindFinger(state, touchID, fingerID);
	if (!slot)
		return;

	slot->normX = normX;
	slot->normY = normY;
	slot->ghostFrames = 0;

	if (!layout)
		return;

	float lx = 0.0f, ly = 0.0f;
	NormToLogical(layout, normX, normY, &lx, &ly);
	slot->lastX = lx;
	slot->lastY = ly;

	// Accumulate camera swivel as the finger moves, so motion that arrives in the
	// same batch as the release still turns the camera.
	if (IsSwipeFinger(state, touchID, fingerID))
	{
		state->pendingSwipeDX += lx - state->swipeLastX;
		state->swipeLastX = lx;
	}

	float dx = lx - slot->downX;
	float dy = ly - slot->downY;
	float travel = sqrtf(dx * dx + dy * dy);
	if (travel > slot->travel)
		slot->travel = travel;

	// A thumb sliding off a button into the fixed stick's reach picks it up.
	if (!slot->showOnly
		&& layout->stick.enabled && !layout->stick.floating
		&& !state->stickFingerActive
		&& !IsSwipeFinger(state, touchID, fingerID))
	{
		TryClaimStick(state, layout, touchID, fingerID, lx, ly);
	}
}

static void ReleaseFinger(TouchControllerState *state, SDL_TouchID touchID, SDL_FingerID fingerID, bool allowTap)
{
	if (!state)
		return;

	TouchFingerSlot *slot = FindFinger(state, touchID, fingerID);
	if (slot)
	{
		if (allowTap && slot->tapCandidate && slot->travel <= TOUCH_TAP_MAX_TRAVEL)
		{
			state->pointerTapPending = true;
			state->pointerTapX = slot->lastX;
			state->pointerTapY = slot->lastY;
		}
		memset(slot, 0, sizeof(*slot));
	}

	if (IsStickFinger(state, touchID, fingerID))
		ReleaseStick(state);
	if (IsSwipeFinger(state, touchID, fingerID))
		ReleaseSwipe(state);			// pendingSwipeDX is still reported by the next evaluation
}

void TouchControls_HandleFingerUp(TouchControllerState *state, SDL_TouchID touchID, SDL_FingerID fingerID)
{
	ReleaseFinger(state, touchID, fingerID, true);
}

void TouchControls_HandleFingerCanceled(TouchControllerState *state, SDL_TouchID touchID, SDL_FingerID fingerID)
{
	ReleaseFinger(state, touchID, fingerID, false);
}

void TouchControls_HandleOtherDeviceInput(TouchControllerState *state)
{
	TouchControls_Hide(state);
}

void TouchControls_HandleMouseMotion(TouchControllerState *state, float dx, float dy)
{
	if (!state || !state->visible)
		return;
	state->mouseMotionAccum += fabsf(dx) + fabsf(dy);
	if (state->mouseMotionAccum >= 10.0f)
		TouchControls_Hide(state);
}

void TouchControls_PruneMissingFingers(TouchControllerState *state,
									   const TouchLiveFinger *liveFingers,
									   int numLiveFingers, int maxGhostFrames)
{
	if (!state)
		return;
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		TouchFingerSlot *slot = &state->fingers[i];
		if (!slot->active)
			continue;

		bool found = false;
		for (int j = 0; j < numLiveFingers; j++)
		{
			if (liveFingers[j].touchId == slot->touchId && liveFingers[j].fingerId == slot->id)
			{
				found = true;
				break;
			}
		}

		if (found)
		{
			slot->ghostFrames = 0;
			continue;
		}

		if (++slot->ghostFrames > maxGhostFrames)
		{
			SDL_TouchID deadTouch = slot->touchId;
			SDL_FingerID deadFinger = slot->id;
			memset(slot, 0, sizeof(*slot));		// a lost finger is never a tap
			if (IsStickFinger(state, deadTouch, deadFinger))
				ReleaseStick(state);
			if (IsSwipeFinger(state, deadTouch, deadFinger))
				ReleaseSwipe(state);
		}
	}
}

void TouchControls_Evaluate(TouchControllerState *state, const TouchConfig *config, const TouchLayout *layout)
{
	if (!state || !layout)
		return;

	if (config && config->overlayMode == kTouchOverlayMode_Off && layout->context != kTouchContext_Menu)
	{
		TouchControls_Hide(state);
		state->lastContext = layout->context;
		return;
	}

	// Switching between menu and gameplay while fingers are down drops them, so a
	// gameplay press can't confirm or cancel the pause menu that just opened.
	if (state->lastContext != layout->context)
	{
		if (state->visible)
			TouchControls_ClearFingers(state);
		state->lastContext = layout->context;
	}

	memset(state->controlPressed, 0, sizeof(state->controlPressed));
	memset(&state->output, 0, sizeof(state->output));

	if (!state->visible)
	{
		memset(state->latchedControlPressed, 0, sizeof(state->latchedControlPressed));
		state->stickX = 0.0f;
		state->stickY = 0.0f;
		state->pendingSwipeDX = 0.0f;
		return;
	}

	state->output.cameraSwipeDX = state->pendingSwipeDX;
	state->pendingSwipeDX = 0.0f;

	// The stick and swipe owners must still be live.
	if (state->stickFingerActive && (!FindFinger(state, state->stickTouchId, state->stickFingerId) || !layout->stick.enabled))
		ReleaseStick(state);
	if (state->swipeFingerActive && (!FindFinger(state, state->swipeTouchId, state->swipeFingerId) || !layout->swipe.enabled))
		ReleaseSwipe(state);

	float rawStickX = 0.0f;
	float rawStickY = 0.0f;

	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		TouchFingerSlot *slot = &state->fingers[i];
		if (!slot->active || slot->showOnly)
			continue;

		float lx = 0.0f, ly = 0.0f;
		NormToLogical(layout, slot->normX, slot->normY, &lx, &ly);

		if (IsStickFinger(state, slot->touchId, slot->id))
		{
			const TouchStickSpec *st = &layout->stick;
			float travel = st->inputTravel > 1.0f ? st->inputTravel : (st->maxTravel > 1.0f ? st->maxTravel : 48.0f);
			float anchorX = st->floating ? ClampFloat(state->stickAnchorX, st->zoneMinX, st->zoneMaxX) : st->restX;
			float anchorY = st->floating ? ClampFloat(state->stickAnchorY, st->zoneMinY, st->zoneMaxY) : st->restY;
			state->stickAnchorX = anchorX;
			state->stickAnchorY = anchorY;
			float dx = (lx - anchorX) / travel;
			float dy = (ly - anchorY) / travel;
			float len = sqrtf(dx * dx + dy * dy);
			if (len > 1.0f)
			{
				dx /= len;
				dy /= len;
			}
			rawStickX = dx;
			rawStickY = dy;
			continue;
		}

		if (IsSwipeFinger(state, slot->touchId, slot->id))
			continue;					// its motion was accumulated as it arrived

		if (slot->tapCandidate)		// menu taps act on the menu, not on overlay buttons they slide over
			continue;

		// The closest button under each finger counts, so a thumb can roll
		// between neighboring buttons without lifting.
		TouchControlId ctrl = HitTestButton(layout, lx, ly);
		if (ctrl != kTouchControl_None)
			state->controlPressed[ctrl] = true;
	}

	// Same-frame FINGER_DOWN + FINGER_UP taps latched since the last evaluation.
	for (int c = 0; c < NUM_TOUCH_CONTROLS; c++)
	{
		if (state->latchedControlPressed[c])
		{
			state->controlPressed[c] = true;
			state->latchedControlPressed[c] = false;
		}
	}

	state->stickX = state->stickFingerActive ? rawStickX : 0.0f;
	state->stickY = state->stickFingerActive ? rawStickY : 0.0f;

	TouchOutputState *out = &state->output;
	const bool *p = state->controlPressed;

	if (layout->context == kTouchContext_Menu)
	{
		out->uiUp		= p[kTouchControl_DirUp];
		out->uiDown		= p[kTouchControl_DirDown];
		out->uiLeft		= p[kTouchControl_DirLeft];
		out->uiRight	= p[kTouchControl_DirRight];
		out->uiConfirm	= p[kTouchControl_MenuConfirm];
		out->uiBack		= p[kTouchControl_MenuBack];
		return;
	}

	if (layout->stick.enabled)
	{
		ApplyStickResponse(state->stickX, state->stickY, &out->moveX, &out->moveY);
	}
	else
	{
		out->moveX = (p[kTouchControl_DirRight] ? 1.0f : 0.0f) - (p[kTouchControl_DirLeft] ? 1.0f : 0.0f);
		out->moveY = (p[kTouchControl_DirDown] ? 1.0f : 0.0f) - (p[kTouchControl_DirUp] ? 1.0f : 0.0f);
	}

	out->jump		= p[kTouchControl_Jump];
	out->shoot		= p[kTouchControl_Shoot];
	out->punch		= p[kTouchControl_Punch];
	out->prevWeapon	= p[kTouchControl_PrevWeapon];
	out->nextWeapon	= p[kTouchControl_NextWeapon];
	out->camera		= p[kTouchControl_Camera];
	out->pause		= p[kTouchControl_Pause];
}

bool TouchControls_ConsumeFreshTap(TouchControllerState *state)
{
	if (!state || !state->freshTapPending)
		return false;
	state->freshTapPending = false;
	return true;
}

bool TouchControls_ConsumePointerTap(TouchControllerState *state, float *outX, float *outY)
{
	if (!state || !state->pointerTapPending)
		return false;
	state->pointerTapPending = false;
	if (outX) *outX = state->pointerTapX;
	if (outY) *outY = state->pointerTapY;
	return true;
}
