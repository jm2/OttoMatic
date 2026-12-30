//
// TouchControlsTests.c
// Unit tests for TouchControls.c: direct-touch device filtering, show/hide rules,
// menu and gameplay layouts across aspect ratios and safe areas, the movement
// stick (fixed, floating) and arrows, camera swipes, menu taps and cancels,
// same-frame taps, context switches and ghost-finger pruning.
//

#include "touch_controls.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

static int gNumChecks = 0;

#define CHECK(cond)																\
	do {																		\
		gNumChecks++;															\
		if (!(cond)) {															\
			fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);		\
			exit(1);															\
		}																		\
	} while (0)

static const TouchConfig kDefaultConfig =
{
	.overlayMode = kTouchOverlayMode_Auto,
	.moveLayout = kTouchMoveLayout_FixedStick,
	.opacity = kTouchOpacity_Medium,
	.scale = kTouchScale_Medium,
	.cameraSwipe = true,
};

static const TouchButtonSpec *FindButton(const TouchLayout *layout, TouchControlId ctrl)
{
	for (int i = 0; i < layout->numButtons; i++)
	{
		if (layout->buttons[i].control == ctrl)
			return &layout->buttons[i];
	}
	return NULL;
}

static float NormX(const TouchLayout *layout, float lx) { return lx / layout->logicalWidth + 0.5f; }
static float NormY(const TouchLayout *layout, float ly) { return ly / layout->logicalHeight + 0.5f; }

static bool Down(TouchControllerState *state, const TouchConfig *cfg, const TouchLayout *layout,
				 SDL_FingerID finger, float lx, float ly)
{
	return TouchControls_HandleFingerDown(state, cfg, layout, 1, SDL_TOUCH_DEVICE_DIRECT, "",
										  finger, NormX(layout, lx), NormY(layout, ly));
}

static void Move(TouchControllerState *state, const TouchLayout *layout, SDL_FingerID finger, float lx, float ly)
{
	TouchControls_HandleFingerMotion(state, layout, 1, SDL_TOUCH_DEVICE_DIRECT, "",
									 finger, NormX(layout, lx), NormY(layout, ly));
}

static void Up(TouchControllerState *state, SDL_FingerID finger)
{
	TouchControls_HandleFingerUp(state, 1, finger);
}

// Reveal the overlay with a harmless touch so later presses register.
static void Reveal(TouchControllerState *state, const TouchConfig *cfg, const TouchLayout *layout)
{
	TouchControls_Reset(state);
	CHECK(Down(state, cfg, layout, 999, 0.0f, layout->safeTop + 2.0f));
	Up(state, 999);
	TouchControls_Evaluate(state, cfg, layout);
	state->pointerTapPending = false;
	CHECK(state->visible);
}

/******************************************************************************/

static void TestDeviceFiltering(void)
{
	// Real direct touchscreens, including Wayland's wl_touch and 2-in-1 Wacom finger digitizers.
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(1, SDL_TOUCH_DEVICE_DIRECT, ""));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(2, SDL_TOUCH_DEVICE_DIRECT, NULL));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(3, SDL_TOUCH_DEVICE_DIRECT, "ELAN Touchscreen"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(4, SDL_TOUCH_DEVICE_DIRECT, "Goodix Capacitive TouchScreen"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(5, SDL_TOUCH_DEVICE_DIRECT, "Virtual core touch (seat0)"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(6, SDL_TOUCH_DEVICE_DIRECT, "Wacom HID 5266 Finger"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(7, SDL_TOUCH_DEVICE_DIRECT, "Wacom Pen and multitouch sensor Finger"));
	CHECK(TouchControls_IsDirectTouchDeviceAllowed(8, SDL_TOUCH_DEVICE_DIRECT, "eGalax Inc. USB TouchController"));

	// Synthetic mouse/pen touches.
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(0, SDL_TOUCH_DEVICE_DIRECT, ""));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(SDL_MOUSE_TOUCHID, SDL_TOUCH_DEVICE_DIRECT, "mouse_input"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(SDL_PEN_TOUCHID, SDL_TOUCH_DEVICE_DIRECT, "pen_input"));

	// Indirect surfaces: trackpads, the Siri Remote, controller touchpads.
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(10, SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE, ""));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(11, SDL_TOUCH_DEVICE_INDIRECT_RELATIVE, ""));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(12, SDL_TOUCH_DEVICE_INVALID, ""));

	// Misreported controllers, trackpads and pens.
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(20, SDL_TOUCH_DEVICE_DIRECT, "Valve Steam Controller"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(21, SDL_TOUCH_DEVICE_DIRECT, "Sony Interactive Entertainment DualSense Touchpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(22, SDL_TOUCH_DEVICE_DIRECT, "PlayStation DualShock 4 Touchpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(23, SDL_TOUCH_DEVICE_DIRECT, "ELAN1200 Chromebook Touchpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(24, SDL_TOUCH_DEVICE_DIRECT, "Apple Internal Keyboard / Trackpad"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(25, SDL_TOUCH_DEVICE_DIRECT, "Wacom Intuos Pen"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(26, SDL_TOUCH_DEVICE_DIRECT, "HID Stylus"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(27, SDL_TOUCH_DEVICE_DIRECT, "pen"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(28, SDL_TOUCH_DEVICE_DIRECT, "Wacom HID 5266 Pen"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(29, SDL_TOUCH_DEVICE_DIRECT, "Sony Wireless Controller"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(30, SDL_TOUCH_DEVICE_DIRECT, "Nintendo Switch Pro Controller"));
	CHECK(!TouchControls_IsDirectTouchDeviceAllowed(31, SDL_TOUCH_DEVICE_DIRECT, "Xbox Wireless Gamepad"));
}

static void TestShowAndHide(void)
{
	TouchControllerState state;
	TouchControls_Reset(&state);
	TouchConfig cfg = kDefaultConfig;
	TouchSafeInsets insets = {0};
	TouchLayout menu, game;
	TouchControls_ComputeLayout(854.0f, 480.0f, &insets, kTouchContext_Menu, &cfg, &menu);
	TouchControls_ComputeLayout(854.0f, 480.0f, &insets, kTouchContext_Gameplay, &cfg, &game);

	// Hidden on boot; motion alone never shows it.
	CHECK(!state.visible);
	CHECK(!TouchControls_ConsumeFreshTap(&state));
	Move(&state, &menu, 100, 0.0f, 0.0f);
	CHECK(!state.visible);

	// Indirect devices and blocked names never show it.
	CHECK(!TouchControls_HandleFingerDown(&state, &cfg, &menu, 2, SDL_TOUCH_DEVICE_INDIRECT_RELATIVE, "", 101, 0.5f, 0.5f));
	CHECK(!TouchControls_HandleFingerDown(&state, &cfg, &menu, 3, SDL_TOUCH_DEVICE_DIRECT, "Steam Controller", 102, 0.5f, 0.5f));
	CHECK(!state.visible);

	// A direct touch shows it and counts as a fresh tap, once.
	CHECK(Down(&state, &cfg, &menu, 200, 0.0f, 0.0f));
	CHECK(state.visible);
	CHECK(TouchControls_ConsumeFreshTap(&state));
	CHECK(!TouchControls_ConsumeFreshTap(&state));
	Up(&state, 200);

	// Mouse jitter keeps it; deliberate mouse motion, keys and pads hide it.
	TouchControls_HandleMouseMotion(&state, 2.0f, 1.0f);
	CHECK(state.visible);
	TouchControls_HandleMouseMotion(&state, 12.0f, 0.0f);
	CHECK(!state.visible);
	CHECK(Down(&state, &cfg, &menu, 201, 0.0f, 0.0f));
	Up(&state, 201);
	TouchControls_HandleOtherDeviceInput(&state);
	CHECK(!state.visible);

	// The touch that reveals a hidden overlay never presses the button under it,
	// even when it slides onto another one; the next touch does.
	const TouchButtonSpec *ok = FindButton(&menu, kTouchControl_MenuConfirm);
	const TouchButtonSpec *back = FindButton(&menu, kTouchControl_MenuBack);
	CHECK(ok && back);
	CHECK(Down(&state, &cfg, &menu, 202, ok->cx, ok->cy));
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(!state.output.uiConfirm);
	Move(&state, &menu, 202, back->cx, back->cy);
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(!state.output.uiBack);
	Up(&state, 202);
	CHECK(Down(&state, &cfg, &menu, 203, ok->cx, ok->cy));
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(state.output.uiConfirm);
	Up(&state, 203);

	// Same in gameplay for Jump, but a revealing touch on the stick moves at once.
	TouchControls_Hide(&state);
	const TouchButtonSpec *jump = FindButton(&game, kTouchControl_Jump);
	CHECK(jump);
	CHECK(Down(&state, &cfg, &game, 204, jump->cx, jump->cy));
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(!state.output.jump);
	Up(&state, 204);

	TouchControls_Hide(&state);
	CHECK(Down(&state, &cfg, &game, 205, game.stick.restX, game.stick.restY));
	CHECK(state.stickFingerActive);
	Move(&state, &game, 205, game.stick.restX + game.stick.inputTravel * 2.0f, game.stick.restY);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveX > 0.99f);
	CHECK(fabsf(state.output.moveY) < 0.001f);
	Up(&state, 205);

	// Off: no gameplay overlay at all, but menus stay touchable so a touch-only
	// device can always get back to Settings.
	TouchControls_Hide(&state);
	cfg.overlayMode = kTouchOverlayMode_Off;
	CHECK(!Down(&state, &cfg, &game, 206, 0.0f, 0.0f));
	CHECK(!state.visible);
	CHECK(!TouchControls_ConsumeFreshTap(&state));
	CHECK(Down(&state, &cfg, &menu, 207, 0.0f, 0.0f));
	CHECK(state.visible);
	Up(&state, 207);
	CHECK(Down(&state, &cfg, &menu, 208, ok->cx, ok->cy));
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(state.output.uiConfirm);
	TouchControls_Evaluate(&state, &cfg, &game);			// entering gameplay while Off hides everything
	CHECK(!state.visible);
	CHECK(!state.output.uiConfirm);
}

static bool CirclesOverlap(float ax, float ay, float ar, float bx, float by, float br)
{
	float dx = ax - bx;
	float dy = ay - by;
	return sqrtf(dx * dx + dy * dy) < ar + br - 0.01f;
}

static void CheckLayoutSane(const TouchLayout *layout)
{
	const float slack = 1.0f;

	for (int i = 0; i < layout->numButtons; i++)
	{
		const TouchButtonSpec *a = &layout->buttons[i];
		float r = a->diameter * 0.5f;

		// Every button is fully on screen and inside the safe area.
		CHECK(a->cx - r >= layout->safeLeft - slack);
		CHECK(a->cx + r <= layout->safeRight + slack);
		CHECK(a->cy - r >= layout->safeTop - slack);
		CHECK(a->cy + r <= layout->safeBottom + slack);

		// Hit areas are at least as large as the art.
		CHECK(a->hitRadius >= r);

		// No two buttons' art overlaps.
		for (int j = i + 1; j < layout->numButtons; j++)
		{
			const TouchButtonSpec *b = &layout->buttons[j];
			CHECK(!CirclesOverlap(a->cx, a->cy, r, b->cx, b->cy, b->diameter * 0.5f));
		}

		// Buttons stay clear of the fixed stick ring.
		if (layout->stick.enabled && !layout->stick.floating)
			CHECK(!CirclesOverlap(a->cx, a->cy, r, layout->stick.restX, layout->stick.restY, layout->stick.ringDiameter * 0.5f));
	}

	if (layout->stick.enabled)
	{
		const TouchStickSpec *st = &layout->stick;
		float r = st->ringDiameter * 0.5f;
		CHECK(st->inputTravel >= st->maxTravel);
		CHECK(st->restX - r >= layout->safeLeft - slack);
		CHECK(st->restY + r <= layout->safeBottom + slack);
		CHECK(st->zoneMinX < st->zoneMaxX);
		CHECK(st->zoneMinY < st->zoneMaxY);
		CHECK(st->zoneMaxX < 0.0f);						// the stick zone stays on the left half
	}
}

static void TestLayoutsAcrossScreens(void)
{
	// 4:3 iPad, 16:9, 19.5:9 and 20:9 phones, 21:9; with and without notch / home-bar insets.
	const float aspects[] = { 4.0f / 3.0f, 16.0f / 10.0f, 16.0f / 9.0f, 19.5f / 9.0f, 20.0f / 9.0f, 21.0f / 9.0f };
	const TouchSafeInsets insetSets[] =
	{
		{0, 0, 0, 0},
		{0.055f, 0.055f, 0.0f, 0.045f},			// landscape iPhone with a notch and home indicator
		{0.03f, 0.0f, 0.0f, 0.0f},				// Android cutout on one side
	};

	for (size_t a = 0; a < sizeof(aspects) / sizeof(aspects[0]); a++)
	{
		float lw = aspects[a] < 4.0f / 3.0f ? 640.0f : 480.0f * aspects[a];
		for (size_t i = 0; i < sizeof(insetSets) / sizeof(insetSets[0]); i++)
		{
			for (uint8_t scale = 0; scale < NUM_TOUCH_SCALE_LEVELS; scale++)
			{
				for (uint8_t move = 0; move < NUM_TOUCH_MOVE_LAYOUTS; move++)
				{
					TouchConfig cfg = kDefaultConfig;
					cfg.scale = scale;
					cfg.moveLayout = move;

					TouchLayout layout;
					TouchControls_ComputeLayout(lw, 480.0f, &insetSets[i], kTouchContext_Gameplay, &cfg, &layout);
					CHECK(layout.context == kTouchContext_Gameplay);
					CheckLayoutSane(&layout);

					CHECK(FindButton(&layout, kTouchControl_Jump));
					CHECK(FindButton(&layout, kTouchControl_Shoot));
					CHECK(FindButton(&layout, kTouchControl_Punch));
					CHECK(FindButton(&layout, kTouchControl_PrevWeapon));
					CHECK(FindButton(&layout, kTouchControl_NextWeapon));
					CHECK(FindButton(&layout, kTouchControl_Camera));
					CHECK(FindButton(&layout, kTouchControl_Pause));
					CHECK(layout.stick.enabled == (move != kTouchMoveLayout_DPad));
					CHECK(layout.stick.floating == (move == kTouchMoveLayout_FloatingStick));
					CHECK((FindButton(&layout, kTouchControl_DirUp) != NULL) == (move == kTouchMoveLayout_DPad));
					CHECK(!FindButton(&layout, kTouchControl_MenuConfirm));

					TouchLayout menu;
					TouchControls_ComputeLayout(lw, 480.0f, &insetSets[i], kTouchContext_Menu, &cfg, &menu);
					CheckLayoutSane(&menu);
					CHECK(!menu.stick.enabled);
					CHECK(!menu.swipe.enabled);
					CHECK(FindButton(&menu, kTouchControl_MenuConfirm));
					CHECK(FindButton(&menu, kTouchControl_MenuBack));
					CHECK(FindButton(&menu, kTouchControl_DirUp));
					CHECK(!FindButton(&menu, kTouchControl_Jump));
				}
			}
		}
	}

	// Larger size settings give larger buttons (where the screen allows).
	TouchConfig small = kDefaultConfig, large = kDefaultConfig;
	small.scale = kTouchScale_Small;
	large.scale = kTouchScale_Large;
	TouchLayout ls, ll;
	TouchControls_ComputeLayout(1066.0f, 480.0f, NULL, kTouchContext_Gameplay, &small, &ls);
	TouchControls_ComputeLayout(1066.0f, 480.0f, NULL, kTouchContext_Gameplay, &large, &ll);
	CHECK(FindButton(&ll, kTouchControl_Jump)->diameter > FindButton(&ls, kTouchControl_Jump)->diameter);

	// Defaults: Large on phones, Medium elsewhere.
	CHECK(TouchControls_ResolveDefaultScale(true, false) == kTouchScale_Large);
	CHECK(TouchControls_ResolveDefaultScale(true, true) == kTouchScale_Medium);
	CHECK(TouchControls_ResolveDefaultScale(false, true) == kTouchScale_Medium);

	// Pressed buttons are always more opaque than idle ones.
	for (uint8_t o = 0; o < NUM_TOUCH_OPACITY_LEVELS; o++)
		CHECK(TouchControls_GetOpacityAlpha(o, true) > TouchControls_GetOpacityAlpha(o, false));
}

static void TestGameplayButtonsAndStick(void)
{
	TouchControllerState state;
	TouchConfig cfg = kDefaultConfig;
	TouchLayout game;
	TouchControls_ComputeLayout(1066.0f, 480.0f, NULL, kTouchContext_Gameplay, &cfg, &game);
	Reveal(&state, &cfg, &game);

	// Each button maps to its own output.
	struct { TouchControlId id; size_t offset; } map[] =
	{
		{ kTouchControl_Jump,		offsetof(TouchOutputState, jump) },
		{ kTouchControl_Shoot,		offsetof(TouchOutputState, shoot) },
		{ kTouchControl_Punch,		offsetof(TouchOutputState, punch) },
		{ kTouchControl_PrevWeapon,	offsetof(TouchOutputState, prevWeapon) },
		{ kTouchControl_NextWeapon,	offsetof(TouchOutputState, nextWeapon) },
		{ kTouchControl_Camera,		offsetof(TouchOutputState, camera) },
		{ kTouchControl_Pause,		offsetof(TouchOutputState, pause) },
	};
	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
	{
		const TouchButtonSpec *b = FindButton(&game, map[i].id);
		CHECK(b);
		CHECK(Down(&state, &cfg, &game, 10 + (SDL_FingerID) i, b->cx, b->cy));
		TouchControls_Evaluate(&state, &cfg, &game);
		int numPressed = 0;
		for (size_t j = 0; j < sizeof(map) / sizeof(map[0]); j++)
			numPressed += *((const bool *) &state.output + map[j].offset) ? 1 : 0;
		CHECK(*((const bool *) &state.output + map[i].offset));
		CHECK(numPressed == 1);
		CHECK(!state.swipeFingerActive);				// buttons win over the swipe area
		CHECK(!state.stickFingerActive);
		Up(&state, 10 + (SDL_FingerID) i);
		TouchControls_Evaluate(&state, &cfg, &game);
		CHECK(!*((const bool *) &state.output + map[i].offset));
	}

	// Stick: dead zone, full throw, diagonal magnitude capped at 1, snapping to cardinals.
	const TouchStickSpec *st = &game.stick;
	CHECK(Down(&state, &cfg, &game, 30, st->restX, st->restY));
	CHECK(state.stickFingerActive);
	Move(&state, &game, 30, st->restX + st->inputTravel * 0.05f, st->restY);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveX == 0.0f && state.output.moveY == 0.0f);

	Move(&state, &game, 30, st->restX, st->restY - st->inputTravel * 3.0f);	// up = forward
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveY < -0.99f);
	CHECK(fabsf(state.output.moveX) < 0.001f);

	Move(&state, &game, 30, st->restX + st->inputTravel * 0.03f, st->restY + st->inputTravel);	// nearly straight down snaps
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveY > 0.99f);
	CHECK(state.output.moveX == 0.0f);

	Move(&state, &game, 30, st->restX + st->inputTravel, st->restY + st->inputTravel);
	TouchControls_Evaluate(&state, &cfg, &game);
	float mag = sqrtf(state.output.moveX * state.output.moveX + state.output.moveY * state.output.moveY);
	CHECK(mag <= 1.0001f && mag > 0.99f);
	CHECK(state.output.moveX > 0.6f && state.output.moveY > 0.6f);

	// Half deflection gives a gentler response than linear.
	Move(&state, &game, 30, st->restX - st->inputTravel * 0.5f, st->restY);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveX < -0.15f && state.output.moveX > -0.5f);

	// A second thumb can shoot while moving; the stick stays put.
	const TouchButtonSpec *shoot = FindButton(&game, kTouchControl_Shoot);
	CHECK(Down(&state, &cfg, &game, 31, shoot->cx, shoot->cy));
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.shoot);
	CHECK(state.output.moveX < -0.15f);
	Up(&state, 31);

	// Releasing the stick recenters it.
	Up(&state, 30);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(!state.stickFingerActive);
	CHECK(state.output.moveX == 0.0f && state.output.moveY == 0.0f);

	// A thumb sliding off a button into the fixed stick's reach picks the stick up.
	const TouchButtonSpec *camera = FindButton(&game, kTouchControl_Camera);
	CHECK(Down(&state, &cfg, &game, 32, camera->cx, camera->cy));
	CHECK(!state.stickFingerActive);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.camera);
	Move(&state, &game, 32, st->restX + st->inputTravel, st->restY);
	CHECK(state.stickFingerActive);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveX > 0.99f);
	CHECK(!state.output.camera);
	Up(&state, 32);
}

static void TestFloatingStickAndArrows(void)
{
	TouchControllerState state;
	TouchConfig cfg = kDefaultConfig;
	cfg.moveLayout = kTouchMoveLayout_FloatingStick;
	TouchLayout game;
	TouchControls_ComputeLayout(1066.0f, 480.0f, NULL, kTouchContext_Gameplay, &cfg, &game);
	const TouchStickSpec *st = &game.stick;
	CHECK(st->enabled && st->floating);
	Reveal(&state, &cfg, &game);

	// The stick anchors where the thumb lands inside its zone...
	float ax = (st->zoneMinX + st->zoneMaxX) * 0.5f;
	float ay = (st->zoneMinY + st->zoneMaxY) * 0.5f;
	CHECK(Down(&state, &cfg, &game, 40, ax, ay));
	CHECK(state.stickFingerActive);
	CHECK(fabsf(state.stickAnchorX - ax) < 0.01f && fabsf(state.stickAnchorY - ay) < 0.01f);
	Move(&state, &game, 40, ax - st->inputTravel, ay);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveX < -0.99f);
	Up(&state, 40);

	// ...and clamps the anchor when the thumb lands past the zone edge.
	CHECK(Down(&state, &cfg, &game, 41, st->zoneMaxX - 1.0f, st->zoneMaxY + 30.0f));
	CHECK(state.stickFingerActive);
	CHECK(state.stickAnchorY <= st->zoneMaxY + 0.01f);
	Up(&state, 41);

	// The right half never grabs the floating stick.
	CHECK(Down(&state, &cfg, &game, 42, game.logicalWidth * 0.25f, ay));
	CHECK(!state.stickFingerActive);
	Up(&state, 42);

	// Pause and camera sit above the zone; touching them never grabs the stick.
	const TouchButtonSpec *camera = FindButton(&game, kTouchControl_Camera);
	CHECK(Down(&state, &cfg, &game, 43, camera->cx, camera->cy));
	CHECK(!state.stickFingerActive);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.camera);
	Up(&state, 43);

	// Arrows give digital movement, including diagonals with two thumbs.
	cfg.moveLayout = kTouchMoveLayout_DPad;
	TouchControls_ComputeLayout(1066.0f, 480.0f, NULL, kTouchContext_Gameplay, &cfg, &game);
	Reveal(&state, &cfg, &game);
	const TouchButtonSpec *upBtn = FindButton(&game, kTouchControl_DirUp);
	const TouchButtonSpec *leftBtn = FindButton(&game, kTouchControl_DirLeft);
	CHECK(upBtn && leftBtn);
	CHECK(Down(&state, &cfg, &game, 44, upBtn->cx, upBtn->cy));
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveY == -1.0f && state.output.moveX == 0.0f);
	CHECK(Down(&state, &cfg, &game, 45, leftBtn->cx, leftBtn->cy));
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveY == -1.0f && state.output.moveX == -1.0f);
	Up(&state, 44);
	Up(&state, 45);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.moveX == 0.0f && state.output.moveY == 0.0f);
}

static void TestCameraSwipe(void)
{
	TouchControllerState state;
	TouchConfig cfg = kDefaultConfig;
	TouchLayout game;
	TouchControls_ComputeLayout(1066.0f, 480.0f, NULL, kTouchContext_Gameplay, &cfg, &game);
	CHECK(game.swipe.enabled);
	Reveal(&state, &cfg, &game);

	// A drag on free space on the right half reports how far it moved each frame.
	float sx = game.logicalWidth * 0.15f;
	float sy = -100.0f;
	CHECK(Down(&state, &cfg, &game, 50, sx, sy));
	CHECK(state.swipeFingerActive);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.cameraSwipeDX == 0.0f);
	Move(&state, &game, 50, sx + 30.0f, sy + 5.0f);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(fabsf(state.output.cameraSwipeDX - 30.0f) < 0.05f);
	TouchControls_Evaluate(&state, &cfg, &game);				// no motion, no turn
	CHECK(state.output.cameraSwipeDX == 0.0f);

	// Motion that arrives in the same batch as the release still turns the camera.
	Move(&state, &game, 50, sx + 60.0f, sy + 5.0f);
	Up(&state, 50);
	CHECK(!state.swipeFingerActive);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(fabsf(state.output.cameraSwipeDX - 30.0f) < 0.05f);
	TouchControls_Evaluate(&state, &cfg, &game);				// reported exactly once
	CHECK(state.output.cameraSwipeDX == 0.0f);
	CHECK(Down(&state, &cfg, &game, 50, sx, sy));
	CHECK(state.swipeFingerActive);

	// Swiping across the buttons doesn't press them.
	const TouchButtonSpec *jump = FindButton(&game, kTouchControl_Jump);
	Move(&state, &game, 50, jump->cx, jump->cy);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(!state.output.jump);
	CHECK(state.output.cameraSwipeDX != 0.0f);

	// Only one swipe finger at a time; the second is ignored.
	CHECK(Down(&state, &cfg, &game, 51, sx, sy + 60.0f));
	Move(&state, &game, 51, sx - 80.0f, sy + 60.0f);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.cameraSwipeDX == 0.0f);
	Up(&state, 51);
	Up(&state, 50);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(!state.swipeFingerActive);
	CHECK(state.output.cameraSwipeDX == 0.0f);

	// The left half is never a swipe area.
	CHECK(Down(&state, &cfg, &game, 52, -game.logicalWidth * 0.25f, -150.0f));
	CHECK(!state.swipeFingerActive);
	Up(&state, 52);

	// The option turns it off.
	cfg.cameraSwipe = false;
	TouchControls_ComputeLayout(1066.0f, 480.0f, NULL, kTouchContext_Gameplay, &cfg, &game);
	CHECK(!game.swipe.enabled);
	CHECK(Down(&state, &cfg, &game, 53, sx, sy));
	CHECK(!state.swipeFingerActive);
	Up(&state, 53);
}

static void TestMenuTaps(void)
{
	TouchControllerState state;
	TouchControls_Reset(&state);
	TouchConfig cfg = kDefaultConfig;
	TouchLayout menu;
	TouchControls_ComputeLayout(854.0f, 480.0f, NULL, kTouchContext_Menu, &cfg, &menu);
	float tx, ty;

	// A tap on the menu itself is reported where the finger lifted, even when it
	// also revealed the overlay.
	CHECK(Down(&state, &cfg, &menu, 60, 12.0f, -40.0f));
	CHECK(!TouchControls_ConsumePointerTap(&state, &tx, &ty));
	Move(&state, &menu, 60, 15.0f, -38.0f);
	Up(&state, 60);
	CHECK(TouchControls_ConsumePointerTap(&state, &tx, &ty));
	CHECK(fabsf(tx - 15.0f) < 0.05f && fabsf(ty + 38.0f) < 0.05f);
	CHECK(!TouchControls_ConsumePointerTap(&state, &tx, &ty));

	// A drag is not a tap.
	CHECK(Down(&state, &cfg, &menu, 61, 0.0f, 0.0f));
	Move(&state, &menu, 61, TOUCH_TAP_MAX_TRAVEL * 2.0f, 0.0f);
	Move(&state, &menu, 61, 0.0f, 0.0f);					// even if it comes back
	Up(&state, 61);
	CHECK(!TouchControls_ConsumePointerTap(&state, &tx, &ty));

	// A press on an overlay button is the button, not a menu tap.
	const TouchButtonSpec *down = FindButton(&menu, kTouchControl_DirDown);
	CHECK(Down(&state, &cfg, &menu, 62, down->cx, down->cy));
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(state.output.uiDown);
	Up(&state, 62);
	CHECK(!TouchControls_ConsumePointerTap(&state, &tx, &ty));

	// A menu tap that slides over an overlay button doesn't press it.
	CHECK(Down(&state, &cfg, &menu, 63, down->cx + down->hitRadius + 4.0f, down->cy));
	Move(&state, &menu, 63, down->cx, down->cy);
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(!state.output.uiDown);
	Up(&state, 63);

	// A canceled touch (the OS took it over) is released without becoming a tap,
	// and other fingers stay down.
	CHECK(Down(&state, &cfg, &menu, 65, 20.0f, -30.0f));
	CHECK(Down(&state, &cfg, &menu, 66, down->cx, down->cy));
	TouchControls_HandleFingerCanceled(&state, 1, 65);
	CHECK(!TouchControls_ConsumePointerTap(&state, &tx, &ty));
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(state.output.uiDown);
	Up(&state, 66);

	// Gameplay touches never become menu taps.
	TouchLayout game;
	TouchControls_ComputeLayout(854.0f, 480.0f, NULL, kTouchContext_Gameplay, &cfg, &game);
	CHECK(Down(&state, &cfg, &game, 64, 0.0f, -200.0f));
	Up(&state, 64);
	CHECK(!TouchControls_ConsumePointerTap(&state, &tx, &ty));
}

static void TestSameFrameTapContextSwitchAndPruning(void)
{
	TouchControllerState state;
	TouchConfig cfg = kDefaultConfig;
	TouchLayout menu, game;
	TouchControls_ComputeLayout(854.0f, 480.0f, NULL, kTouchContext_Menu, &cfg, &menu);
	TouchControls_ComputeLayout(854.0f, 480.0f, NULL, kTouchContext_Gameplay, &cfg, &game);

	// FINGER_DOWN and FINGER_UP between two evaluations still register once.
	Reveal(&state, &cfg, &game);
	const TouchButtonSpec *jump = FindButton(&game, kTouchControl_Jump);
	CHECK(Down(&state, &cfg, &game, 70, jump->cx, jump->cy));
	Up(&state, 70);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.jump);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(!state.output.jump);

	// Opening the pause menu drops held fingers, so a held button can't
	// immediately confirm something in the menu.
	const TouchButtonSpec *pause = FindButton(&game, kTouchControl_Pause);
	CHECK(Down(&state, &cfg, &game, 71, pause->cx, pause->cy));
	CHECK(Down(&state, &cfg, &game, 72, game.stick.restX, game.stick.restY));
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.pause);
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(!state.output.uiConfirm && !state.output.uiBack && !state.output.uiUp);
	CHECK(!state.stickFingerActive);
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
		CHECK(!state.fingers[i].active);
	CHECK(state.visible);

	// A tap on the pause menu in its very first frame counts: the touch arrives
	// with the menu layout before any menu evaluation has run, while the
	// gameplay Pause finger is still held.
	Reveal(&state, &cfg, &game);
	CHECK(Down(&state, &cfg, &game, 77, pause->cx, pause->cy));
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.pause);
	const TouchButtonSpec *confirm = FindButton(&menu, kTouchControl_MenuConfirm);
	CHECK(confirm != NULL);
	CHECK(Down(&state, &cfg, &menu, 78, confirm->cx, confirm->cy));
	Up(&state, 78);
	TouchControls_Evaluate(&state, &cfg, &menu);
	CHECK(state.output.uiConfirm);
	CHECK(!state.output.pause);
	Up(&state, 77);

	// The first touch after returning to gameplay (say, right after Resume) keeps
	// working: the menu's leftover finger is dropped, not the new one.
	Reveal(&state, &cfg, &game);
	TouchControls_Evaluate(&state, &cfg, &menu);					// the pause menu was showing
	CHECK(state.visible && state.lastContext == kTouchContext_Menu);
	CHECK(Down(&state, &cfg, &menu, 75, 0.0f, 0.0f));			// a menu finger still held
	CHECK(Down(&state, &cfg, &game, 76, game.stick.restX, game.stick.restY));
	CHECK(state.lastContext == kTouchContext_Gameplay);
	CHECK(state.stickFingerActive);
	Move(&state, &game, 76, game.stick.restX + 200.0f, game.stick.restY);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.stickFingerActive);
	CHECK(state.output.moveX > 0.9f);
	int stillDown = 0;
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
		stillDown += state.fingers[i].active ? 1 : 0;
	CHECK(stillDown == 1);
	Up(&state, 76);

	// Fingers SDL stopped reporting are dropped after the grace period.
	Reveal(&state, &cfg, &game);
	CHECK(Down(&state, &cfg, &game, 73, game.stick.restX, game.stick.restY));
	CHECK(Down(&state, &cfg, &game, 74, jump->cx, jump->cy));
	TouchLiveFinger live[] = { { 1, 74 } };
	for (int frame = 0; frame < 3; frame++)
		TouchControls_PruneMissingFingers(&state, live, 1, 3);
	CHECK(state.stickFingerActive);								// still within grace
	TouchControls_PruneMissingFingers(&state, live, 1, 3);
	CHECK(!state.stickFingerActive);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.output.jump);									// the live finger survives
	CHECK(state.output.moveX == 0.0f && state.output.moveY == 0.0f);

	// All ten fingers can be tracked; an eleventh is accepted but ignored.
	Reveal(&state, &cfg, &game);
	for (int i = 0; i < TOUCH_MAX_FINGERS + 1; i++)
		CHECK(Down(&state, &cfg, &game, 100 + i, 0.0f, 0.0f));
	int active = 0;
	for (int i = 0; i < TOUCH_MAX_FINGERS; i++)
		active += state.fingers[i].active ? 1 : 0;
	CHECK(active == TOUCH_MAX_FINGERS);

	// Losing focus (ClearFingers) releases everything but keeps the overlay up.
	TouchControls_ClearFingers(&state);
	TouchControls_Evaluate(&state, &cfg, &game);
	CHECK(state.visible);
	CHECK(!state.output.jump && !state.output.shoot);
}

int main(void)
{
	TestDeviceFiltering();
	TestShowAndHide();
	TestLayoutsAcrossScreens();
	TestGameplayButtonsAndStick();
	TestFloatingStickAndArrows();
	TestCameraSwipe();
	TestMenuTaps();
	TestSameFrameTapContextSwitchAndPruning();
	printf("TouchControlsTests: all %d checks passed\n", gNumChecks);
	return 0;
}
