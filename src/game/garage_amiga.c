/** ****************************************************************************
 *
 * \file	garage_amiga.c
 *
 * \brief	Amiga mode: the price of a spare part in integer arithmetic.
 *
 * \details	The Amiga partner of the 8087 code in garage.c
 * 			(docs/amiga.md, A3b).
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/garage.h"

#include "game/amiga.h"
#include "game/exe.h"
#include "game/random.h"
#include "game/state.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define GARAGE_AMIGA_WORN_OUT 10000 /**< Wear that leaves nothing. */
#define GARAGE_AMIGA_ENGINE	  0		/**< Kinds of parts. */
#define GARAGE_AMIGA_GEARBOX  1
#define GARAGE_AMIGA_CARB	  2
#define GARAGE_AMIGA_INTAKE	  3
#define GARAGE_AMIGA_TIRES	  4

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	The price a buyer pays for a spare part.
 *
 * \param	part			DS offset of the part record.
 *
 * \return	The price, a multiple of 5.
 *
 * \details	Part of SellSpareParts (Amiga 48:021c..02d0), the partner of
 * 			garage__partPrice. The base is the part record's own price
 * 			(the PC takes 100 for the stock engine; the Amiga's parts
 * 			table has 100 there). With c = (10000 - wear) / 100, engines
 * 			and transmissions fetch base * 9c / 1000 (the PC adds part
 * 			of the rest), carburetors and manifolds base * (70 + a
 * 			random 0..19) / 100, tires nothing, other kinds the base.
 *
 ******************************************************************************/
uint16_t garage_amigaPartPrice(
	uint16_t part
) {
	int32_t	 price = exe_readS16((uint16_t)(part + STATE_PART_PRICE));
	int16_t	 wear = exe_readS16((uint16_t)(part + STATE_PART_KIND));
	int16_t	 index = exe_readS16((uint16_t)(part + STATE_PART_VALUE));
	uint16_t entry = (uint16_t)(STATE_PARTS + index * 8);
	int8_t	 kind = (int8_t)*exe_data((uint16_t)(entry + STATE_PARTS_KIND));
	int32_t	 left = amiga_div32(
		 (int16_t)(GARAGE_AMIGA_WORN_OUT - wear),
		 100
	 );

	switch (kind & 7) {
		case GARAGE_AMIGA_ENGINE:
		case GARAGE_AMIGA_GEARBOX:
			price = amiga_div32(amiga_mul32(left * 9, price), 1000);
			break;

		case GARAGE_AMIGA_CARB:
		case GARAGE_AMIGA_INTAKE: {
			int16_t percent = (int16_t)(random_next(20) + 70);

			price = amiga_div32(amiga_mul32(percent, price), 100);
			break;
		}

		case GARAGE_AMIGA_TIRES:
			price = 0;
			break;

		default:
			break;
	}

	return (uint16_t)(amiga_div32(price, 5) * 5);
}
