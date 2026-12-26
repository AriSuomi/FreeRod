/** ****************************************************************************
 *
 * \file	save.h
 *
 * \brief	Saved games: the slot lists, saving and loading.
 *
 ******************************************************************************/

#ifndef GAME_SAVE_H_INCLUDED
#define GAME_SAVE_H_INCLUDED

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

#define SAVE_HEADER_SIZE	 0x24 /**< Bytes of state at DS:0x7e9a. */
#define SAVE_AMIGA_CANCELLED 1003 /**< save_amigaLoad: no game picked. */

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

void save_scanSlots(
	int16_t withEmpty
);

void save_fileName(
	int16_t slot,
	char *	pName,
	size_t	size
);

bool save_write(
	const char * pName
);

bool save_read(
	const char * pName,
	bool *		 pOpened
);

int16_t save_load(void);

void save_save(void);

int16_t save_amigaLoad(void);

void save_amigaSave(void);

bool save_dumpState(
	const char * pPath
);

#endif // GAME_SAVE_H_INCLUDED
