/** ****************************************************************************
 *
 * \file	garage.h
 *
 * \brief	The garage: the screen the game is played from.
 *
 ******************************************************************************/

#ifndef GAME_GARAGE_H_INCLUDED
#define GAME_GARAGE_H_INCLUDED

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

#define GARAGE_KEEP			  0		/**< garage_show: garage on screen. */
#define GARAGE_DRAW			  1		/**< garage_show: draw it. */
#define GARAGE_WIPE_IN		  2		/**< garage_show: draw and wipe in. */
#define GARAGE_SWITCH_CAR	  3		/**< garage_show: switch active car. */
#define GARAGE_GAME_END		  0x29a /**< garage_show: game is over. */

#define GARAGE_AMIGA_DRIVE_IN 1 /**< garage_amigaShow: car drives in. */
#define GARAGE_AMIGA_PARKED	  2 /**< garage_amigaShow: car at rest. */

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

int16_t garage_show(
	int16_t mode
);

void garage_setMusicPicture(
	bool playing
);

void garage_clearCarName(void);

void garage_sellParts(void);

int16_t garage_ownedCars(void);

void garage_paint(void);

void garage_modifyBody(
	uint8_t partBit
);

void garage_stickers(void);

void garage_carInfo(void);

void garage_gearbox(void);

void garage_tires(void);

void garage_listSpares(
	int8_t	   kind,
	uint16_t * pParts,
	int8_t *   pPercents,
	int16_t	   first
);

/* The sums of a sale, for the screens of both programs */

uint16_t garage_partPrice(
	uint16_t part
);

uint16_t garage_saleLimit(
	uint16_t price
);

bool garage_saleTooHigh(
	uint16_t price,
	uint16_t asked
);

uint16_t garage_saleOffer(
	uint16_t limit,
	int		 round
);

bool garage_saleRefused(
	uint16_t asked,
	uint16_t offer
);

/* Amiga mode (garage_amiga.c) */

void garage_amigaShow(
	int16_t mode
);

void garage_amigaCalendar(
	bool keepOpen
);

void garage_amigaInfo(
	uint16_t car
);

void garage_amigaTransmission(
	uint16_t car
);

void garage_amigaHood(
	uint16_t car
);

void garage_amigaPeek(
	uint16_t car
);

void garage_amigaModifyBody(
	uint16_t car,
	uint16_t mod
);

void garage_amigaSticker(
	uint16_t car
);

void garage_amigaPaint(
	uint16_t car
);

void garage_amigaTires(
	uint16_t car
);

uint16_t garage_amigaPartPrice(
	uint16_t part
);

void garage_amigaList(
	bool cars
);

#endif // GAME_GARAGE_H_INCLUDED
