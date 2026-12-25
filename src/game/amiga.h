/** ****************************************************************************
 *
 * \file	amiga.h
 *
 * \brief	Data of the Amiga program, read from Street_Rod.
 *
 * \details	Amiga mode (docs/amiga.md) runs the game from the Amiga files.
 * 			amiga_load reads the Amiga program Street_Rod, an AmigaDOS
 * 			hunk file, and keeps its hunks in memory, relocated to the
 * 			addresses of the Ghidra import (hunk N at 0x10000 * (N + 1)).
 * 			Tables and texts are read from there by hunk and offset; the
 * 			port does not contain them.
 *
 ******************************************************************************/

#ifndef GAME_AMIGA_H_INCLUDED
#define GAME_AMIGA_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define AMIGA_PALETTE_COUNT 7 /**< Palette tables in hunk 57. */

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

bool amiga_load(void);

void amiga_unload(void);

void amiga_usePcRules(void);

bool amiga_looks(void);

bool amiga_rules(void);

const uint8_t * amiga_loadFile(
	const char * pName,
	int			 disk,
	size_t *	 pSize
);

const uint8_t * amiga_data(
	int		 hunk,
	uint32_t offset,
	uint32_t length
);

uint16_t amiga_readU16(
	int		 hunk,
	uint32_t offset
);

uint32_t amiga_readU32(
	int		 hunk,
	uint32_t offset
);

int32_t amiga_mul32(
	int32_t left,
	int32_t right
);

int32_t amiga_div32(
	int32_t dividend,
	int32_t divisor
);

void amiga_setPalette(
	int number
);

#endif // GAME_AMIGA_H_INCLUDED
