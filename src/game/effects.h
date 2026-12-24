/** ****************************************************************************
 *
 * \file	effects.h
 *
 * \brief	The sound effects: PC speaker and Amiga samples.
 *
 ******************************************************************************/

#ifndef GAME_EFFECTS_H_INCLUDED
#define GAME_EFFECTS_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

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

void effects_errorBeep(void);

void effects_warble77e1(void);

void effects_warble7817(void);

void effects_noise7841(void);

void effects_crash(void);

void effects_bump(void);

void effects_bolt(void);

void effects_wheelSwap(
	int16_t enable
);

void effects_sticker(
	int16_t enable
);

void effects_pump(
	int16_t enable
);

void effects_tireChange(
	int16_t enable
);

void effects_track76da(
	int16_t enable
);

void effects_amigaGiveBack(void);

void effects_amigaJack(
	int pitch
);

void effects_amigaTireRoll(
	bool enable
);

void effects_amigaSticker(void);

void effects_amigaPaint(void);

void effects_amigaRemovePart(void);

void effects_amigaPump(
	bool enable
);

void effects_amigaSlide(
	bool enable
);

void effects_amigaBoltTurn(
	bool enable
);

void effects_amigaInputError(void);

void effects_amigaDrink(void);

void effects_amigaBoltDone(void);

void effects_amigaTireDone(void);

void effects_amigaPartDone(void);

void effects_amigaBolt(void);

void effects_amigaCarRuns(
	bool complete
);

void effects_amigaStarter(void);

void effects_amigaEngine(
	bool enable
);

void effects_amigaEngineSet(
	int pitch,
	int volume
);

void effects_amigaSecondEngine(
	bool enable
);

void effects_amigaSecondEngineSet(
	int pitch,
	int volume
);

void effects_amigaSiren(
	bool enable
);

void effects_amigaSqueal(void);

void effects_amigaBreakdown(void);

void effects_amigaCrash(void);

void effects_amigaBump(void);

void effects_amigaHit(
	int pitch
);

#endif // GAME_EFFECTS_H_INCLUDED
