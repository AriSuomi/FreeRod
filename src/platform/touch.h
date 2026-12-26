/** ****************************************************************************
 *
 * \file	touch.h
 *
 * \brief	Touch screen: taps as mouse clicks, on-screen driving controls
 * 			and the on-screen keyboard.
 *
 * \details	Internal to platform/. platform.c passes SDL's events to it and
 * 			implements the plat_input* functions, through which touches
 * 			become the same pointer and key input as a mouse and a
 * 			keyboard. Game code uses only plat_setDriving, plat_beginText
 * 			and plat_endText of platform.h.
 *
 ******************************************************************************/

#ifndef PLATFORM_TOUCH_H_INCLUDED
#define PLATFORM_TOUCH_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <SDL3/SDL.h>
#include <stdbool.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

/* touch.c */

void plat_touchOpen(
	SDL_Window *   pWindow,
	SDL_Renderer * pRenderer
);

void plat_touchClose(void);

void plat_touchEvent(
	const SDL_Event * pEvent
);

void plat_touchUpdate(void);

void plat_touchPointerRead(void);

bool plat_touchTyping(void);

void plat_touchDraw(void);

/* platform.c */

void plat_inputKey(
	int	 key,
	bool pressed
);

void plat_inputPointer(
	float outputX,
	float outputY
);

void plat_inputButton(
	bool pressed
);

SDL_Rect plat_inputPicture(void);

#endif // PLATFORM_TOUCH_H_INCLUDED
