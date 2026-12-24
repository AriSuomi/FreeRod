/** ****************************************************************************
 *
 * \file	music.h
 *
 * \brief	The track player: the music on the PC speaker.
 *
 ******************************************************************************/

#ifndef GAME_MUSIC_H_INCLUDED
#define GAME_MUSIC_H_INCLUDED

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

/**
 * Segments of the tracks as the game holds them (Ghidra shows 3e6b and
 * 3f93).
 */
#define MUSIC_TRACK_SEGMENT	 0x2e6b /**< The music. */
#define MUSIC_EFFECT_SEGMENT 0x2f93 /**< The looping effects. */

#define MUSIC_REPEATS		 0x5858 /**< DS: repeat list of the music. */
#define MUSIC_EFFECT_REPEATS 0x587e /**< DS: repeat list of the effects. */

#define MUSIC_FIRST_WORD	 2	/**< music_startTrack: first word of a track. */
#define MUSIC_START_DELAY	 10 /**< music_startTrack: delay of the music. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * An instrument of the Amiga's music (srl.ins).
 */
typedef struct music_amiga_instrument_tag {
	uint16_t envelope; /**< How the volume changes during a note. */
	uint16_t cycles;   /**< Times to play the sample, 0 for ever. */
	uint16_t length;   /**< Number of samples. */
	uint32_t offset;   /**< First sample in the sample memory. */
} music_AmigaInstrument;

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

void music_init(void);

bool music_amigaLoad(
	bool pal
);

void music_amigaUnload(void);

void music_amigaDisable(void);

void music_amigaSetTune(
	int tune
);

void music_amigaStartRandom(void);

void music_amigaStartRace(void);

void music_amigaStop(void);

void music_amigaResume(void);

void music_amigaToggle(void);

void music_amigaAllow(
	bool allowed
);

bool music_amigaAllowed(void);

bool music_amigaOn(void);

bool music_amigaPlaying(void);

void music_amigaCue(
	int		 first,
	int		 second,
	uint16_t period
);

bool music_amigaHold(void);

void music_amigaRelease(
	bool allowed
);

void music_amigaMute(
	bool muted
);

void music_amigaLend(
	int	 channel,
	bool lent
);

void music_amigaSample(
	int		 channel,
	uint32_t offset,
	uint32_t length,
	uint16_t period,
	int16_t	 volume,
	uint16_t cycles
);

void music_amigaSet(
	int		 channel,
	uint16_t period,
	int16_t	 volume
);

const music_AmigaInstrument * music_amigaInstrument(
	int index
);

void music_timerTick(void);

void music_startTrack(
	int16_t index,
	int16_t delay
);

void music_stop(void);

void music_resume(void);

void music_toggle(void);

void music_pause(
	int16_t pause
);

void music_playEffectTrack(
	uint16_t offset,
	uint16_t segment,
	uint16_t repeatList
);

void music_setEffectVibrato(
	int16_t enable,
	int16_t row,
	int16_t steps,
	int16_t depth,
	int16_t speed
);

#endif // GAME_MUSIC_H_INCLUDED
