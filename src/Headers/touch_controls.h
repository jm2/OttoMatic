//
// touch_controls.h
// Context-aware touch overlay for Otto Matic: layout, direct-touch device
// filtering and the finger state machine. Kept free of GL/window state so the
// unit tests in Tests/TouchControlsTests.c can exercise every path.
//

#pragma once

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TOUCH_MAX_FINGERS			10
#define TOUCH_MAX_LAYOUT_BUTTONS	14
#define TOUCH_TAP_MAX_TRAVEL		14.0f		// logical units a finger may drift and still count as a tap

typedef enum
{
	kTouchOverlayMode_Auto = 0,		// hidden on boot; shown by a direct touchscreen press, hidden again by other devices
	kTouchOverlayMode_Off = 1,		// no gameplay overlay; menu touches stay live so touch-only devices are never stranded
	NUM_TOUCH_OVERLAY_MODES
} TouchOverlayMode;

typedef enum
{
	kTouchMoveLayout_FixedStick = 0,	// thumb stick anchored in the lower-left corner
	kTouchMoveLayout_FloatingStick = 1,	// stick appears wherever the left thumb lands
	kTouchMoveLayout_DPad = 2,			// four digital arrow buttons
	NUM_TOUCH_MOVE_LAYOUTS
} TouchMoveLayout;

typedef enum
{
	kTouchOpacity_Low = 0,
	kTouchOpacity_Medium = 1,
	kTouchOpacity_High = 2,
	NUM_TOUCH_OPACITY_LEVELS
} TouchOpacityLevel;

typedef enum
{
	kTouchScale_Small = 0,
	kTouchScale_Medium = 1,
	kTouchScale_Large = 2,
	NUM_TOUCH_SCALE_LEVELS
} TouchScaleLevel;

typedef enum
{
	kTouchContext_Menu = 0,
	kTouchContext_Gameplay = 1,
} TouchContext;

typedef enum
{
	kTouchControl_None = 0,
	kTouchControl_DirLeft,
	kTouchControl_DirRight,
	kTouchControl_DirUp,
	kTouchControl_DirDown,
	kTouchControl_MenuConfirm,
	kTouchControl_MenuBack,
	kTouchControl_Jump,
	kTouchControl_Shoot,
	kTouchControl_Punch,
	kTouchControl_PrevWeapon,
	kTouchControl_NextWeapon,
	kTouchControl_Camera,
	kTouchControl_Pause,
	NUM_TOUCH_CONTROLS
} TouchControlId;

typedef struct
{
	uint8_t		overlayMode;		// TouchOverlayMode
	uint8_t		moveLayout;			// TouchMoveLayout
	uint8_t		opacity;			// TouchOpacityLevel
	uint8_t		scale;				// TouchScaleLevel
	bool		cameraSwipe;		// drag on the free right half of the screen swivels the camera
} TouchConfig;

// Safe-area insets as fractions [0, 0.40] of the full window dimensions.
typedef struct
{
	float left;
	float right;
	float top;
	float bottom;
} TouchSafeInsets;

typedef struct
{
	TouchControlId	control;
	int				spriteId;
	float			cx;
	float			cy;
	float			diameter;
	float			hitRadius;
} TouchButtonSpec;

typedef struct
{
	bool	enabled;
	bool	floating;
	float	restX;
	float	restY;
	float	ringDiameter;
	float	nubDiameter;
	float	maxTravel;			// visual nub travel radius inside the ring
	float	inputTravel;		// thumb travel for full deflection (>= maxTravel)
	float	claimRadius;
	float	zoneMinX;
	float	zoneMaxX;
	float	zoneMinY;
	float	zoneMaxY;
} TouchStickSpec;

typedef struct
{
	bool	enabled;
	float	minX;
	float	maxX;
	float	minY;
	float	maxY;
} TouchSwipeZone;

// All coordinates are logical 2D units centered on the screen (x right, y down),
// the same space the menus use for their mouse hit-testing.
typedef struct
{
	TouchContext	context;
	float			logicalWidth;
	float			logicalHeight;
	float			safeLeft;
	float			safeRight;
	float			safeTop;
	float			safeBottom;
	TouchStickSpec	stick;
	TouchSwipeZone	swipe;
	int				numButtons;
	TouchButtonSpec	buttons[TOUCH_MAX_LAYOUT_BUTTONS];
} TouchLayout;

typedef struct
{
	SDL_TouchID		touchId;
	SDL_FingerID	fingerId;
} TouchLiveFinger;

typedef struct
{
	SDL_TouchID		touchId;
	SDL_FingerID	id;
	float			normX;
	float			normY;
	float			downX;				// logical position at touch-down
	float			downY;
	float			lastX;				// most recent logical position
	float			lastY;
	float			travel;				// furthest logical distance from the touch-down point
	bool			active;
	bool			showOnly;			// revealed a hidden overlay; ignored for button hits until lifted
	bool			tapCandidate;		// menu touch that missed every button: may become a pointer tap
	int				ghostFrames;
} TouchFingerSlot;

typedef struct
{
	float	moveX;				// [-1, +1], + is right
	float	moveY;				// [-1, +1], + is toward the bottom of the screen (backward)
	float	cameraSwipeDX;		// logical units the camera-swipe finger moved since the last evaluation
	bool	jump;
	bool	shoot;
	bool	punch;
	bool	prevWeapon;
	bool	nextWeapon;
	bool	camera;
	bool	pause;
	bool	uiUp;
	bool	uiDown;
	bool	uiLeft;
	bool	uiRight;
	bool	uiConfirm;
	bool	uiBack;
} TouchOutputState;

typedef struct
{
	bool				visible;
	bool				freshTapPending;
	bool				stickFingerActive;
	SDL_TouchID			stickTouchId;
	SDL_FingerID		stickFingerId;
	float				stickAnchorX;
	float				stickAnchorY;
	float				stickX;
	float				stickY;
	bool				swipeFingerActive;
	SDL_TouchID			swipeTouchId;
	SDL_FingerID		swipeFingerId;
	float				swipeLastX;
	float				pendingSwipeDX;		// camera-swipe motion not yet reported by TouchControls_Evaluate
	bool				pointerTapPending;
	float				pointerTapX;
	float				pointerTapY;
	float				mouseMotionAccum;
	TouchContext		lastContext;
	TouchFingerSlot		fingers[TOUCH_MAX_FINGERS];
	bool				controlPressed[NUM_TOUCH_CONTROLS];
	bool				latchedControlPressed[NUM_TOUCH_CONTROLS];
	TouchOutputState	output;
} TouchControllerState;

void TouchControls_Reset(TouchControllerState *state);
void TouchControls_ClearFingers(TouchControllerState *state);
void TouchControls_Hide(TouchControllerState *state);

// True only for real direct touchscreens: rejects mouse/pen-synthesized touches,
// trackpads, and controller touch surfaces (Steam Controller, DualSense...).
bool TouchControls_IsDirectTouchDeviceAllowed(SDL_TouchID touchID,
											  SDL_TouchDeviceType deviceType,
											  const char *deviceName);

float TouchControls_GetOpacityAlpha(uint8_t opacityLevel, bool pressed);
float TouchControls_GetScaleMultiplier(uint8_t scaleLevel);

// Default overlay size: Large on phones, Medium on tablets, Chromebooks and computers.
uint8_t TouchControls_ResolveDefaultScale(bool isMobilePlatform, bool isTabletOrDesktopFormFactor);
uint8_t TouchControls_GetDefaultScale(void);

// Lay out every control for the given context. Rendering and hit-testing both
// consume this exact layout, so they can never drift apart.
void TouchControls_ComputeLayout(float logicalWidth, float logicalHeight,
								 const TouchSafeInsets *insets,
								 TouchContext context,
								 const TouchConfig *config,
								 TouchLayout *outLayout);

// Direct-touch finger down. Shows the overlay (Auto mode) if the device is allowed.
// Returns true if the event was accepted as a direct touch.
bool TouchControls_HandleFingerDown(TouchControllerState *state,
									const TouchConfig *config,
									const TouchLayout *layout,
									SDL_TouchID touchID,
									SDL_TouchDeviceType deviceType,
									const char *deviceName,
									SDL_FingerID fingerID,
									float normX, float normY);

// Motion of an already-tracked finger. Never shows a hidden overlay.
void TouchControls_HandleFingerMotion(TouchControllerState *state,
									  const TouchLayout *layout,
									  SDL_TouchID touchID,
									  SDL_TouchDeviceType deviceType,
									  const char *deviceName,
									  SDL_FingerID fingerID,
									  float normX, float normY);

void TouchControls_HandleFingerUp(TouchControllerState *state,
								  SDL_TouchID touchID,
								  SDL_FingerID fingerID);
// The OS took the touch away (a system gesture, an incoming call...): release the
// finger without treating it as a tap.
void TouchControls_HandleFingerCanceled(TouchControllerState *state, SDL_TouchID touchID, SDL_FingerID fingerID);

// Keyboard, physical gamepad, or real mouse click/wheel: hide immediately.
void TouchControls_HandleOtherDeviceInput(TouchControllerState *state);

// Accumulate real (not touch-emulated) mouse motion and hide once it is deliberate.
void TouchControls_HandleMouseMotion(TouchControllerState *state, float dx, float dy);

// Drop ghost fingers that have been missing from SDL's live list for > maxGhostFrames.
void TouchControls_PruneMissingFingers(TouchControllerState *state,
									   const TouchLiveFinger *liveFingers,
									   int numLiveFingers, int maxGhostFrames);

// Evaluate the active fingers against the layout to produce this frame's output.
void TouchControls_Evaluate(TouchControllerState *state,
							const TouchConfig *config,
							const TouchLayout *layout);

// Consume a pending direct-touch press (dismisses splash screens and the like).
bool TouchControls_ConsumeFreshTap(TouchControllerState *state);

// Consume a pending menu tap that landed outside every overlay button.
// Coordinates are centered logical units (see TouchLayout).
bool TouchControls_ConsumePointerTap(TouchControllerState *state, float *outX, float *outY);

#ifdef __cplusplus
}
#endif
