/** ****************************************************************************
 *
 * \file	amigads.h
 *
 * \brief	The PC-layout data segment of the Amiga mode.
 *
 * \details	In Amiga mode the game state and the constants the PC functions
 * 			read stay in a 64 KB image laid out like the PC data segment
 * 			(docs/amiga.md, decision 2). amigads_build fills it from the
 * 			Amiga program: texts and tables found there by
 * 			tools/AmigaDsMap.java, and converters for tables whose Amiga
 * 			layout differs.
 *
 ******************************************************************************/

#ifndef GAME_AMIGADS_H_INCLUDED
#define GAME_AMIGADS_H_INCLUDED

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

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

const char * amigads_text(
	uint32_t address
);

int amigads_build(
	uint8_t * pImage
);

int amigads_addLooks(
	uint8_t * pImage
);

#endif // GAME_AMIGADS_H_INCLUDED
