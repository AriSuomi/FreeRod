/** ****************************************************************************
 *
 * \file	touch.c
 *
 * \brief	Touch screen: taps as mouse clicks, on-screen driving controls
 * 			and the on-screen keyboard.
 *
 * \details	Outside a drive a finger is the mouse with its left button
 * 			held. The game moves its cursor by the mouse's motion and takes
 * 			a click where the cursor was before that motion, which is right
 * 			for a mouse but not for a finger that lands somewhere else. So a
 * 			tap first moves the pointer, and presses the button in the
 * 			poll after the one in which the game has read the new position.
 *
 * 			In a drive (plat_setDriving) buttons are shown beside the
 * 			picture, or over its edges when there is no room. They press
 * 			the keys the game drives with: the cursor keys and the space
 * 			bar. The game's one shift key shifts up with the gas and down
 * 			with the brake held, so the two gear buttons press the pair for
 * 			TOUCH_SHIFT_MS; the car is moved about 6 times a second, and
 * 			that is long enough for it to see both.
 *
 * 			A slow car without gas falls out of its gear at once. One thumb
 * 			works GEAR+ and the gas, so GEAR+ keeps the gas on while it is
 * 			held and for TOUCH_GAS_MS after that, unless a pedal is used.
 *
 * 			An iPhone has no Back button, and its keyboard for numbers no
 * 			Enter key. There an ESC button is shown in a drive that Esc can
 * 			end, and ESC and OK beside the text field while the game reads a
 * 			text (TOUCH_OWN_KEYS). An iPhone's keyboard has no key to put it
 * 			away either and can cover buttons of the game, so ESC first does
 * 			that.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <SDL3/SDL.h>
#include <string.h>

#include "platform/platform.h"
#include "platform/touch.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define TOUCH_FINGERS		10	 /**< Fingers followed at the same time. */
#define TOUCH_SHIFT_MS		250	 /**< How long a gear button works. */
#define TOUCH_GAS_MS		1000 /**< Gas after GEAR+, to reach the pedal. */
#define TOUCH_REPEAT_MS		100	 /**< Repeat time of the held keys. */
#define TOUCH_CIRCLE_POINTS 40	 /**< Corners of a drawn circle. */
#define TOUCH_FONT			8	 /**< Size of SDL's debug font. */
#define TOUCH_FIELD_MARGIN	8	 /**< Room for a finger around a text field. */
#define TOUCH_LEFT_CORNER	0	 /**< Anchor: bottom left. */
#define TOUCH_RIGHT_CORNER	1	 /**< Anchor: bottom right. */

/**
 * Show buttons for Esc and Enter: the system has no keys for them. A PC build
 * can define it to try them.
 */
#ifndef TOUCH_OWN_KEYS
#	ifdef SDL_PLATFORM_IOS
#		define TOUCH_OWN_KEYS 1
#	else
#		define TOUCH_OWN_KEYS 0
#	endif
#endif

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * The on-screen buttons.
 */
typedef enum touch__button_tag {
	TOUCH_NONE = -1,
	TOUCH_STEER_LEFT,
	TOUCH_STEER_RIGHT,
	TOUCH_BRAKE,
	TOUCH_GAS,
	TOUCH_GEAR_DOWN,
	TOUCH_GEAR_UP,
	TOUCH_ESCAPE, /**< TOUCH_OWN_KEYS: in a drive and beside a text. */
	TOUCH_ENTER,  /**< TOUCH_OWN_KEYS: beside a text. */
	TOUCH_BUTTONS
} touch__Button;

/**
 * The keys the buttons press.
 */
typedef enum touch__key_tag {
	TOUCH_KEY_LEFT,
	TOUCH_KEY_RIGHT,
	TOUCH_KEY_UP,
	TOUCH_KEY_DOWN,
	TOUCH_KEY_ESCAPE,
	TOUCH_KEY_SHIFT, /**< Last: the direction key must be down first. */
	TOUCH_KEYS
} touch__Key;

/**
 * Where a button is and what it shows.
 */
typedef struct touch__look_tag {
	int			 corner; /**< TOUCH_LEFT_CORNER or TOUCH_RIGHT_CORNER. */
	int			 column; /**< Buttons between it and the screen's side. */
	int			 row;	 /**< Buttons between it and the bottom. */
	const char * pLabel; /**< Text, or NULL for an arrow. */
	int			 arrow;	 /**< -1: arrow to the left, 1: to the right. */
} touch__Look;

/**
 * A finger on the screen.
 */
typedef struct touch__finger_tag {
	bool		 down;	/**< Slot in use. */
	SDL_FingerID id;	/**< SDL's number of the finger. */
	SDL_FPoint	 place; /**< Where it is, in output pixels. */
} touch__Finger;

/**
 * Progress of a tap.
 */
typedef enum touch__tap_tag {
	TOUCH_TAP_NONE,	 /**< No press is due. */
	TOUCH_TAP_MOVED, /**< The pointer moved; the game has not read it. */
	TOUCH_TAP_READ	 /**< The game has; press at the next poll. */
} touch__Tap;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static touch__Finger * touch__findFinger(
	SDL_FingerID id
);

static void touch__fingerDown(
	const SDL_TouchFingerEvent * pEvent
);

static void touch__fingerUp(
	const SDL_TouchFingerEvent * pEvent
);

static void touch__releaseAll(void);

static void touch__endPointer(void);

static SDL_FPoint touch__outputPlace(
	const SDL_TouchFingerEvent * pEvent
);

static float touch__room(void);

static float touch__radius(void);

static SDL_FRect touch__area(void);

static SDL_FPoint touch__center(
	touch__Button button
);

static bool touch__shown(
	touch__Button button
);

static touch__Button touch__buttonAt(
	SDL_FPoint place
);

static bool touch__buttonHeld(
	touch__Button button
);

static void touch__setKeys(
	const bool * pWanted
);

static void touch__showKeyboard(void);

static bool touch__onField(
	SDL_FPoint place
);

static void touch__drawCircle(
	SDL_FPoint center,
	float	   radius,
	SDL_FColor color
);

static void touch__drawArrow(
	SDL_FPoint center,
	float	   radius,
	int		   direction,
	SDL_FColor color
);

static void touch__drawLabel(
	SDL_FPoint	 center,
	float		 radius,
	const char * pLabel
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

static const touch__Look touch__looks[TOUCH_BUTTONS] = {
	[TOUCH_STEER_LEFT] = { TOUCH_LEFT_CORNER,  0, 0, NULL,	  -1 },
	[TOUCH_STEER_RIGHT] = { TOUCH_LEFT_CORNER,  1, 0, NULL,	   1	 },
	[TOUCH_BRAKE] = { TOUCH_RIGHT_CORNER, 1, 0, "BRAKE", 0  },
	[TOUCH_GAS] = { TOUCH_RIGHT_CORNER, 0, 0, "GAS",	 0  },
	[TOUCH_GEAR_DOWN] = { TOUCH_RIGHT_CORNER, 1, 1, "GEAR-", 0  },
	[TOUCH_GEAR_UP] = { TOUCH_RIGHT_CORNER, 0, 1, "GEAR+", 0	 },
	[TOUCH_ESCAPE] = { TOUCH_LEFT_CORNER,  0, 0, "ESC",   0	 },
	[TOUCH_ENTER] = { TOUCH_RIGHT_CORNER, 0, 0, "OK",	  0	},
};

static const int touch__keyCodes[TOUCH_KEYS] = {
	[TOUCH_KEY_LEFT] = PLAT_KEY_LEFT,
	[TOUCH_KEY_RIGHT] = PLAT_KEY_RIGHT,
	[TOUCH_KEY_UP] = PLAT_KEY_UP,
	[TOUCH_KEY_DOWN] = PLAT_KEY_DOWN,
	[TOUCH_KEY_ESCAPE] = PLAT_KEY_ESCAPE,
	[TOUCH_KEY_SHIFT] = ' ',
};

static SDL_Window *	  touch__window;   /**< The game window. */
static SDL_Renderer * touch__renderer; /**< Its renderer. */

static bool touch__used;	/**< The player has a touch screen. */
static bool touch__driving; /**< The driving controls are active. */
static bool touch__escape;	/**< Esc does something in this drive. */

static touch__Finger touch__fingers[TOUCH_FINGERS];

static touch__Finger * touch__pPointer; /**< The finger that is the mouse. */
static touch__Tap	   touch__tap;		/**< Its tap. */
static bool			   touch__pressed;	/**< The mouse button is held. */
static bool			   touch__lifted;	/**< Release after the press. */

static bool		touch__keysDown[TOUCH_KEYS]; /**< Keys pressed now. */
static uint64_t touch__repeatAt;			 /**< When held keys repeat. */

static touch__Button touch__gear = TOUCH_NONE; /**< Gear button at work. */
static uint64_t		 touch__gearUntil;		   /**< When it is done. */
static uint64_t		 touch__gasUntil;		   /**< Gas kept on after GEAR+. */

static bool		touch__typing;	/**< The game reads a text. */
static bool		touch__numeric; /**< Only digits. */
static SDL_Rect touch__field;	/**< Its field, in game pixels. */

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Start handling touches.
 *
 * \param	pWindow			The game window.
 * \param	pRenderer		Its renderer.
 *
 * \details	A phone shows the driving controls from the first drive on, a
 * 			PC only once its screen was touched.
 *
 ******************************************************************************/
void plat_touchOpen(
	SDL_Window *   pWindow,
	SDL_Renderer * pRenderer
) {
	touch__window = pWindow;
	touch__renderer = pRenderer;

#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
	touch__used = true;
#endif
}

/** ****************************************************************************
 *
 * \brief	Forget the window and all touches.
 *
 ******************************************************************************/
void plat_touchClose(void) {
	touch__releaseAll();
	touch__window = NULL;
	touch__renderer = NULL;
	touch__driving = false;
	touch__typing = false;
}

/** ****************************************************************************
 *
 * \brief	Show or hide the driving controls.
 *
 * \param	driving			true while the player drives.
 * \param	escape			The drive reads Esc: show a button for it, where
 * 							the system has none.
 *
 * \details	Keys and the mouse button held by a finger are released, so
 * 			nothing stays pressed across the change.
 *
 ******************************************************************************/
void plat_setDriving(
	bool driving,
	bool escape
) {
	touch__escape = escape;

	if (driving == touch__driving) {
		return;
	}

	touch__endPointer();
	touch__driving = driving;

	if (!driving) {
		const bool none[TOUCH_KEYS] = { false };

		touch__gear = TOUCH_NONE;
		touch__gasUntil = 0;
		touch__setKeys(none);
	}
}

/** ****************************************************************************
 *
 * \brief	The game starts reading a text: show the on-screen keyboard.
 *
 * \param	left			Left edge of the field in game pixels.
 * \param	top				Top edge of the field in game pixels.
 * \param	width			Width of the field.
 * \param	height			Height of the field.
 * \param	numeric			Only digits are read.
 *
 * \details	Does nothing without a touch screen.
 *
 ******************************************************************************/
void plat_beginText(
	int	 left,
	int	 top,
	int	 width,
	int	 height,
	bool numeric
) {
	if (!touch__used || touch__window == NULL || plat_fixedClock()) {
		return;
	}

	touch__typing = true;
	touch__numeric = numeric;
	touch__field = (SDL_Rect) { left, top, width, height };
	touch__showKeyboard();
}

/** ****************************************************************************
 *
 * \brief	The game has read the text: hide the on-screen keyboard.
 *
 ******************************************************************************/
void plat_endText(void) {
	if (touch__typing) {
		touch__typing = false;
		SDL_StopTextInput(touch__window);
	}
}

/** ****************************************************************************
 *
 * \brief	Tell whether text comes from the on-screen keyboard.
 *
 * \retval	true	It can send several keys at once, faster than the game
 * 					reads them.
 * \retval	false	It is not in use.
 *
 ******************************************************************************/
bool plat_touchTyping(void) {
	return touch__typing;
}

/** ****************************************************************************
 *
 * \brief	Handle an SDL event, if it is about touches.
 *
 * \param	pEvent			The event.
 *
 ******************************************************************************/
void plat_touchEvent(
	const SDL_Event * pEvent
) {
	switch (pEvent->type) {
		case SDL_EVENT_FINGER_DOWN:
			touch__fingerDown(&pEvent->tfinger);
			break;

		case SDL_EVENT_FINGER_MOTION: {
			touch__Finger * pFinger =
				touch__findFinger(pEvent->tfinger.fingerID);

			if (pFinger == NULL) {
				break;
			}

			pFinger->place = touch__outputPlace(&pEvent->tfinger);

			if (pFinger == touch__pPointer) {
				plat_inputPointer(pFinger->place.x, pFinger->place.y);
			}

			break;
		}

		case SDL_EVENT_FINGER_UP:
		case SDL_EVENT_FINGER_CANCELED:
			touch__fingerUp(&pEvent->tfinger);
			break;

		case SDL_EVENT_WILL_ENTER_BACKGROUND:
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			/* The system does not report fingers lifted meanwhile. */
			touch__releaseAll();
			break;

		default:
			break;
	}
}

/** ****************************************************************************
 *
 * \brief	Turn the fingers into mouse button and keys. Call once per poll,
 * 			after the events.
 *
 ******************************************************************************/
void plat_touchUpdate(void) {
	if (touch__tap == TOUCH_TAP_READ) {
		touch__tap = TOUCH_TAP_NONE;
		touch__pressed = true;
		plat_inputButton(true);
	}

	if (touch__pressed && touch__lifted) {
		touch__pressed = false;
		plat_inputButton(false);
	}

	if (!touch__driving) {
		return;
	}

	uint64_t now = SDL_GetTicks();

	if (touch__gear != TOUCH_NONE && now >= touch__gearUntil) {
		touch__gear = TOUCH_NONE;
	}

	if (touch__buttonHeld(TOUCH_GAS) || touch__buttonHeld(TOUCH_BRAKE) ||
		touch__gear == TOUCH_GEAR_DOWN) {
		touch__gasUntil = 0;
	} else if (touch__buttonHeld(TOUCH_GEAR_UP) ||
			   touch__gear == TOUCH_GEAR_UP) {
		touch__gasUntil = now + TOUCH_GAS_MS;
	}

	bool wanted[TOUCH_KEYS];

	wanted[TOUCH_KEY_LEFT] = touch__buttonHeld(TOUCH_STEER_LEFT);
	wanted[TOUCH_KEY_RIGHT] = touch__buttonHeld(TOUCH_STEER_RIGHT);
	wanted[TOUCH_KEY_ESCAPE] = touch__buttonHeld(TOUCH_ESCAPE);
	wanted[TOUCH_KEY_SHIFT] = touch__gear != TOUCH_NONE;

	if (touch__gear != TOUCH_NONE) {
		wanted[TOUCH_KEY_UP] = touch__gear == TOUCH_GEAR_UP;
		wanted[TOUCH_KEY_DOWN] = touch__gear == TOUCH_GEAR_DOWN;
	} else {
		wanted[TOUCH_KEY_DOWN] = touch__buttonHeld(TOUCH_BRAKE);
		wanted[TOUCH_KEY_UP] =
			(touch__buttonHeld(TOUCH_GAS) || now < touch__gasUntil) &&
			!wanted[TOUCH_KEY_DOWN];
	}

	touch__setKeys(wanted);
}

/** ****************************************************************************
 *
 * \brief	The game has read the pointer's position.
 *
 ******************************************************************************/
void plat_touchPointerRead(void) {
	if (touch__tap == TOUCH_TAP_MOVED) {
		touch__tap = TOUCH_TAP_READ;
	}
}

/** ****************************************************************************
 *
 * \brief	Draw the buttons over the finished picture.
 *
 ******************************************************************************/
void plat_touchDraw(void) {
	if ((!touch__driving && !touch__typing) || !touch__used) {
		return;
	}

	float		  radius = touch__radius();
	SDL_BlendMode blend;

	SDL_GetRenderDrawBlendMode(touch__renderer, &blend);
	SDL_SetRenderDrawBlendMode(touch__renderer, SDL_BLENDMODE_BLEND);

	for (int button = 0; button < TOUCH_BUTTONS; button++) {
		if (!touch__shown((touch__Button)button)) {
			continue;
		}

		const touch__Look * pLook = &touch__looks[button];
		SDL_FPoint			center = touch__center((touch__Button)button);
		bool				held = touch__buttonHeld((touch__Button)button) ||
			touch__gear == (touch__Button)button;
		SDL_FColor face = { 0.35F, 0.35F, 0.4F, held ? 0.85F : 0.45F };
		SDL_FColor mark = { 1.0F, 1.0F, 1.0F, 0.9F };

		if (button == TOUCH_GAS) {
			face.g = 0.6F;
		} else if (button == TOUCH_BRAKE) {
			face.r = 0.75F;
		}

		touch__drawCircle(center, radius, face);

		if (pLook->pLabel == NULL) {
			touch__drawArrow(center, radius, pLook->arrow, mark);
		} else {
			touch__drawLabel(center, radius, pLook->pLabel);
		}
	}

	SDL_SetRenderDrawBlendMode(touch__renderer, blend);
}

/** ****************************************************************************
 *
 * \brief	Find a finger that is on the screen.
 *
 * \param	id				SDL's number of the finger.
 *
 * \return	The finger, or NULL.
 *
 ******************************************************************************/
static touch__Finger * touch__findFinger(
	SDL_FingerID id
) {
	for (int index = 0; index < TOUCH_FINGERS; index++) {
		touch__Finger * pFinger = &touch__fingers[index];

		if (pFinger->down && pFinger->id == id) {
			return pFinger;
		}
	}

	return NULL;
}

/** ****************************************************************************
 *
 * \brief	A finger touches the screen.
 *
 * \param	pEvent			SDL's event.
 *
 * \details	In a drive a gear button starts here, once per touch; the
 * 			other buttons follow the fingers in plat_touchUpdate, so that
 * 			a thumb can slide from one to the other. Otherwise the first
 * 			finger becomes the mouse.
 *
 ******************************************************************************/
static void touch__fingerDown(
	const SDL_TouchFingerEvent * pEvent
) {
	touch__Finger * pFinger = touch__findFinger(pEvent->fingerID);

	touch__used = true;

	for (int index = 0; pFinger == NULL && index < TOUCH_FINGERS; index++) {
		if (!touch__fingers[index].down) {
			pFinger = &touch__fingers[index];
		}
	}

	if (pFinger == NULL) {
		return;
	}

	pFinger->down = true;
	pFinger->id = pEvent->fingerID;
	pFinger->place = touch__outputPlace(pEvent);

	if (touch__driving) {
		touch__Button button = touch__buttonAt(pFinger->place);

		if (button == TOUCH_GEAR_DOWN || button == TOUCH_GEAR_UP) {
			touch__gear = button;
			touch__gearUntil = SDL_GetTicks() + TOUCH_SHIFT_MS;
		}

		return;
	}

	if (touch__typing) {
		touch__Button button = touch__buttonAt(pFinger->place);

		if (button == TOUCH_ESCAPE && SDL_ScreenKeyboardShown(touch__window)) {
			/* A touch on the field brings it back. */
			SDL_StopTextInput(touch__window);

			return;
		}

		if (button != TOUCH_NONE) {
			int key = button == TOUCH_ESCAPE ? PLAT_KEY_ESCAPE : PLAT_KEY_ENTER;

			plat_inputKey(key, true);
			plat_inputKey(key, false);

			return;
		}
	}

	if (touch__pPointer != NULL) {
		return;
	}

	/* The player may have put the keyboard away. */
	if (touch__typing && touch__onField(pFinger->place) &&
		!SDL_ScreenKeyboardShown(touch__window)) {
		touch__showKeyboard();
	}

	touch__endPointer();
	touch__pPointer = pFinger;
	touch__lifted = false;
	touch__tap = TOUCH_TAP_MOVED;
	plat_inputPointer(pFinger->place.x, pFinger->place.y);
}

/** ****************************************************************************
 *
 * \brief	A finger leaves the screen.
 *
 * \param	pEvent			SDL's event.
 *
 * \details	The mouse button is released in plat_touchUpdate, after a press
 * 			that is still due.
 *
 ******************************************************************************/
static void touch__fingerUp(
	const SDL_TouchFingerEvent * pEvent
) {
	touch__Finger * pFinger = touch__findFinger(pEvent->fingerID);

	if (pFinger == NULL) {
		return;
	}

	pFinger->down = false;

	if (pFinger == touch__pPointer) {
		touch__pPointer = NULL;
		touch__lifted = true;
	}
}

/** ****************************************************************************
 *
 * \brief	Lift all fingers.
 *
 ******************************************************************************/
static void touch__releaseAll(void) {
	const bool none[TOUCH_KEYS] = { false };

	memset(touch__fingers, 0, sizeof touch__fingers);
	touch__gear = TOUCH_NONE;
	touch__gasUntil = 0;
	touch__endPointer();
	touch__setKeys(none);
}

/** ****************************************************************************
 *
 * \brief	Drop a tap that is due and release the mouse button.
 *
 ******************************************************************************/
static void touch__endPointer(void) {
	touch__pPointer = NULL;
	touch__tap = TOUCH_TAP_NONE;

	if (touch__pressed) {
		touch__pressed = false;
		plat_inputButton(false);
	}
}

/** ****************************************************************************
 *
 * \brief	Where a touch is on the output.
 *
 * \param	pEvent			SDL's event, with a place from 0 to 1.
 *
 * \return	The place in output pixels.
 *
 ******************************************************************************/
static SDL_FPoint touch__outputPlace(
	const SDL_TouchFingerEvent * pEvent
) {
	int width = 0;
	int height = 0;

	SDL_GetRenderOutputSize(touch__renderer, &width, &height);

	return (SDL_FPoint) { pEvent->x * (float)width, pEvent->y * (float)height };
}

/** ****************************************************************************
 *
 * \brief	The part of the output that no notch or system bar covers.
 *
 * \return	The area in output pixels.
 *
 ******************************************************************************/
static SDL_FRect touch__area(void) {
	int		 width = 0;
	int		 height = 0;
	int		 windowWidth = 0;
	int		 windowHeight = 0;
	SDL_Rect safe;

	SDL_GetRenderOutputSize(touch__renderer, &width, &height);
	SDL_GetWindowSize(touch__window, &windowWidth, &windowHeight);

	SDL_FRect area = { 0.0F, 0.0F, (float)width, (float)height };

	if (windowWidth > 0 && windowHeight > 0 &&
		SDL_GetWindowSafeArea(touch__window, &safe) && safe.w > 0 &&
		safe.h > 0) {
		float scaleX = (float)width / (float)windowWidth;
		float scaleY = (float)height / (float)windowHeight;

		area.x = (float)safe.x * scaleX;
		area.y = (float)safe.y * scaleY;
		area.w = (float)safe.w * scaleX;
		area.h = (float)safe.h * scaleY;
	}

	return area;
}

/** ****************************************************************************
 *
 * \brief	The room beside the picture.
 *
 * \return	Width of the narrower side in output pixels.
 *
 ******************************************************************************/
static float touch__room(void) {
	SDL_FRect area = touch__area();
	SDL_Rect  picture = plat_inputPicture();
	float	  left = (float)picture.x - area.x;
	float	  right = area.x + area.w - (float)(picture.x + picture.w);

	return SDL_min(left, right);
}

/** ****************************************************************************
 *
 * \brief	The size of the buttons.
 *
 * \return	Radius in output pixels: two buttons fill the room beside the
 * 			picture, within limits a thumb can use.
 *
 ******************************************************************************/
static float touch__radius(void) {
	SDL_FRect area = touch__area();

	return SDL_clamp(touch__room() / 4.4F, area.h * 0.09F, area.h * 0.14F);
}

/** ****************************************************************************
 *
 * \brief	The center of a button.
 *
 * \param	button			The button.
 *
 * \return	Its center in output pixels.
 *
 * \details	Without room for two columns the gear buttons are above each
 * 			other, so that they do not hide the gear shift on the panel.
 * 			The buttons beside a text end where its field does: the
 * 			system moves the picture up until the field is just above the
 * 			keyboard. ESC is at the top in a drive, away from the thumbs.
 *
 ******************************************************************************/
static SDL_FPoint touch__center(
	touch__Button button
) {
	const touch__Look * pLook = &touch__looks[button];
	SDL_FRect			area = touch__area();
	float				radius = touch__radius();
	float				step = radius * 2.2F;
	int					column = pLook->column;
	int					row = pLook->row;

	if (button == TOUCH_GEAR_DOWN && touch__room() < step * 1.9F) {
		column = 0;
		row = 2;
	}

	float side = radius * 1.1F + (float)column * step;
	float bottom = area.y + area.h - radius * 1.4F - (float)row * step;

	if (touch__typing) {
		SDL_Rect picture = plat_inputPicture();
		int		 last = touch__field.y + touch__field.h;
		int		 end = picture.y + last * picture.h / PLAT_HEIGHT;

		bottom = (float)end - radius;
		bottom = SDL_max(bottom, area.y + radius);
	} else if (button == TOUCH_ESCAPE) {
		bottom = area.y + radius * 1.4F;
	}

	if (pLook->corner == TOUCH_LEFT_CORNER) {
		return (SDL_FPoint) { area.x + side, bottom };
	}

	return (SDL_FPoint) { area.x + area.w - side, bottom };
}

/** ****************************************************************************
 *
 * \brief	Tell whether a button is on the screen.
 *
 * \param	button			The button.
 *
 * \retval	true	It is shown and works.
 * \retval	false	It is not there.
 *
 ******************************************************************************/
static bool touch__shown(
	touch__Button button
) {
	if (button == TOUCH_ESCAPE) {
		return TOUCH_OWN_KEYS &&
			((touch__driving && touch__escape) || touch__typing);
	}

	if (button == TOUCH_ENTER) {
		return TOUCH_OWN_KEYS && touch__typing;
	}

	return touch__driving;
}

/** ****************************************************************************
 *
 * \brief	The button at a place.
 *
 * \param	place			Place in output pixels.
 *
 * \return	The nearest button, if the place is on it or, in a drive,
 * 			close to it, or TOUCH_NONE.
 *
 ******************************************************************************/
static touch__Button touch__buttonAt(
	SDL_FPoint place
) {
	float		  reach = touch__radius() * (touch__driving ? 1.5F : 1.0F);
	float		  nearest = reach * reach;
	touch__Button found = TOUCH_NONE;

	for (int button = 0; button < TOUCH_BUTTONS; button++) {
		if (!touch__shown((touch__Button)button)) {
			continue;
		}

		SDL_FPoint center = touch__center((touch__Button)button);
		float	   x = place.x - center.x;
		float	   y = place.y - center.y;
		float	   distance = x * x + y * y;

		if (distance < nearest) {
			nearest = distance;
			found = (touch__Button)button;
		}
	}

	return found;
}

/** ****************************************************************************
 *
 * \brief	Tell whether a finger is on a button.
 *
 * \param	button			The button.
 *
 * \retval	true	At least one is.
 * \retval	false	None is.
 *
 ******************************************************************************/
static bool touch__buttonHeld(
	touch__Button button
) {
	for (int index = 0; index < TOUCH_FINGERS; index++) {
		const touch__Finger * pFinger = &touch__fingers[index];

		if (pFinger->down && touch__buttonAt(pFinger->place) == button) {
			return true;
		}
	}

	return false;
}

/** ****************************************************************************
 *
 * \brief	Press and release keys until the wanted ones are down.
 *
 * \param	pWanted			For each touch__Key whether it is to be down.
 *
 * \details	Releases come first. Held direction keys repeat like those of
 * 			a keyboard, because the game forgets held keys when it changes
 * 			screens. The shift key does not: each press shifts. Nor does
 * 			Esc, which ends what is on the screen.
 *
 ******************************************************************************/
static void touch__setKeys(
	const bool * pWanted
) {
	uint64_t now = SDL_GetTicks();
	bool	 repeat = now >= touch__repeatAt;

	if (repeat) {
		touch__repeatAt = now + TOUCH_REPEAT_MS;
	}

	for (int key = 0; key < TOUCH_KEYS; key++) {
		if (touch__keysDown[key] && !pWanted[key]) {
			plat_inputKey(touch__keyCodes[key], false);
		}
	}

	for (int key = 0; key < TOUCH_KEYS; key++) {
		bool again =
			repeat && key != TOUCH_KEY_SHIFT && key != TOUCH_KEY_ESCAPE;

		if (pWanted[key] && (!touch__keysDown[key] || again)) {
			plat_inputKey(touch__keyCodes[key], true);
		}

		touch__keysDown[key] = pWanted[key];
	}
}

/** ****************************************************************************
 *
 * \brief	Show the on-screen keyboard for the text field.
 *
 * \details	SDL turns its characters into key events, which platform.c
 * 			handles like those of a real keyboard. The field's place lets
 * 			the system keep it above the keyboard.
 *
 ******************************************************************************/
static void touch__showKeyboard(void) {
	SDL_Rect picture = plat_inputPicture();
	int		 windowWidth = 0;
	int		 windowHeight = 0;
	int		 width = 0;
	int		 height = 0;

	SDL_GetWindowSize(touch__window, &windowWidth, &windowHeight);
	SDL_GetRenderOutputSize(touch__renderer, &width, &height);

	if (width <= 0 || height <= 0) {
		return;
	}

	int left = picture.x + touch__field.x * picture.w / PLAT_WIDTH;
	int top = picture.y + touch__field.y * picture.h / PLAT_HEIGHT;

	SDL_Rect area = {
		left * windowWidth / width,
		top * windowHeight / height,
		touch__field.w * picture.w / PLAT_WIDTH * windowWidth / width,
		touch__field.h * picture.h / PLAT_HEIGHT * windowHeight / height,
	};
	SDL_PropertiesID properties = SDL_CreateProperties();

	SDL_SetNumberProperty(
		properties,
		SDL_PROP_TEXTINPUT_TYPE_NUMBER,
		touch__numeric ? SDL_TEXTINPUT_TYPE_NUMBER : SDL_TEXTINPUT_TYPE_TEXT
	);
	SDL_SetBooleanProperty(
		properties,
		SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN,
		false
	);
	SDL_SetBooleanProperty(
		properties,
		SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN,
		false
	);
	SDL_SetTextInputArea(touch__window, &area, 0);
	SDL_StartTextInputWithProperties(touch__window, properties);
	SDL_DestroyProperties(properties);
}

/** ****************************************************************************
 *
 * \brief	Tell whether a touch is on the text field.
 *
 * \param	place			The touch in output pixels.
 *
 * \details	Only such a touch brings the keyboard back. One on a button
 * 			ends the text, and the keyboard would then come up over the
 * 			next screen.
 *
 ******************************************************************************/
static bool touch__onField(
	SDL_FPoint place
) {
	SDL_Rect picture = plat_inputPicture();
	float	 left = (float)(touch__field.x - TOUCH_FIELD_MARGIN);
	float	 top = (float)(touch__field.y - TOUCH_FIELD_MARGIN);
	float	 x = (place.x - (float)picture.x) * PLAT_WIDTH / (float)picture.w;
	float	 y = (place.y - (float)picture.y) * PLAT_HEIGHT / (float)picture.h;

	return x >= left && y >= top &&
		x < left + (float)(touch__field.w + 2 * TOUCH_FIELD_MARGIN) &&
		y < top + (float)(touch__field.h + 2 * TOUCH_FIELD_MARGIN);
}

/** ****************************************************************************
 *
 * \brief	Draw a filled circle.
 *
 * \param	center			Center in output pixels.
 * \param	radius			Radius in output pixels.
 * \param	color			Color.
 *
 ******************************************************************************/
static void touch__drawCircle(
	SDL_FPoint center,
	float	   radius,
	SDL_FColor color
) {
	SDL_Vertex corners[TOUCH_CIRCLE_POINTS + 1];
	int		   order[TOUCH_CIRCLE_POINTS * 3];

	memset(corners, 0, sizeof corners);
	corners[TOUCH_CIRCLE_POINTS].position = center;
	corners[TOUCH_CIRCLE_POINTS].color = color;

	for (int index = 0; index < TOUCH_CIRCLE_POINTS; index++) {
		float angle =
			2.0F * SDL_PI_F * (float)index / (float)TOUCH_CIRCLE_POINTS;

		corners[index].position.x = center.x + radius * SDL_cosf(angle);
		corners[index].position.y = center.y + radius * SDL_sinf(angle);
		corners[index].color = color;
		order[index * 3] = TOUCH_CIRCLE_POINTS;
		order[index * 3 + 1] = index;
		order[index * 3 + 2] = (index + 1) % TOUCH_CIRCLE_POINTS;
	}

	SDL_RenderGeometry(
		touch__renderer,
		NULL,
		corners,
		TOUCH_CIRCLE_POINTS + 1,
		order,
		TOUCH_CIRCLE_POINTS * 3
	);
}

/** ****************************************************************************
 *
 * \brief	Draw an arrow to the left or right.
 *
 * \param	center			Center of the button in output pixels.
 * \param	radius			Radius of the button.
 * \param	direction		-1: left, 1: right.
 * \param	color			Color.
 *
 ******************************************************************************/
static void touch__drawArrow(
	SDL_FPoint center,
	float	   radius,
	int		   direction,
	SDL_FColor color
) {
	SDL_Vertex corners[3];
	float	   reach = radius * 0.5F * (float)direction;

	memset(corners, 0, sizeof corners);
	corners[0].position = (SDL_FPoint) { center.x + reach, center.y };
	corners[1].position =
		(SDL_FPoint) { center.x - reach * 0.7F, center.y - radius * 0.5F };
	corners[2].position =
		(SDL_FPoint) { center.x - reach * 0.7F, center.y + radius * 0.5F };

	for (int index = 0; index < 3; index++) {
		corners[index].color = color;
	}

	SDL_RenderGeometry(touch__renderer, NULL, corners, 3, NULL, 0);
}

/** ****************************************************************************
 *
 * \brief	Write a button's label in its middle.
 *
 * \param	center			Center of the button in output pixels.
 * \param	radius			Radius of the button.
 * \param	pLabel			The text.
 *
 ******************************************************************************/
static void touch__drawLabel(
	SDL_FPoint	 center,
	float		 radius,
	const char * pLabel
) {
	float length = (float)(strlen(pLabel) * TOUCH_FONT);
	float scale = radius * 1.5F / (float)(5 * TOUCH_FONT);

	SDL_SetRenderScale(touch__renderer, scale, scale);
	SDL_SetRenderDrawColor(touch__renderer, 255, 255, 255, 230);
	SDL_RenderDebugText(
		touch__renderer,
		center.x / scale - length / 2.0F,
		center.y / scale - (float)TOUCH_FONT / 2.0F,
		pLabel
	);
	SDL_SetRenderScale(touch__renderer, 1.0F, 1.0F);
}
