/** ****************************************************************************
 *
 * \file	race_amiga.c
 *
 * \brief	Amiga mode: the result of a race.
 *
 * \details	Hunk 53 of the Amiga version, the partner of race.c, which
 * 			lends it the parts that change the player's cars. Texts are
 * 			read from the Amiga data hunk 57 (A4 is hunk 57 + 0x8000).
 * 			Hook: **looks** for all
 * 			pictures and texts.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/race.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h> /* snprintf only; no file access or printing */
#include <string.h>

#include "game/amiga.h"
#include "game/effects.h"
#include "game/cars.h"
#include "game/driving.h"
#include "game/exe.h"
#include "game/globals.h"
#include "game/hotdata.h"
#include "game/lib.h"
#include "game/music.h"
#include "game/random.h"
#include "game/screen.h"
#include "game/state.h"
#include "game/video.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define RACE_AMIGA_HUNK		  57	 /**< The data hunk (A4 - 0x8000). */
#define RACE_AMIGA_FMT_WON	  0x466e /**< A4-0x3992: "Your``winning``..." */
#define RACE_AMIGA_CONGRAT	  0x46a2 /**< A4-0x395e: "Congratulations !" */
#define RACE_AMIGA_FMT_LOST	  0x46b4 /**< A4-0x394c: "In %d.%d sec ..." */
#define RACE_AMIGA_FMT_LOST_2 0x46d8 /**< A4-0x3928: "of the distance..." */
#define RACE_AMIGA_TEXT_MAX	  64	 /**< Longest text read, with its NUL. */
#define RACE_AMIGA_WINS		  0x4660 /**< u16[6]: message for each bet. */
#define RACE_AMIGA_PLUS_TIRES 0x4730 /**< "Plus tires !" */
#define RACE_AMIGA_PARTS	  0x1ae8 /**< "$123 for parts and ..." */
#define RACE_AMIGA_REPAIR	  0x1b20 /**< "Damn. It'll cost $123 ..." */

/*
 * Screens and messages.
 */
#define RACE_AMIGA_TIMES		0x18 /**< Screen: the times. */
#define RACE_AMIGA_PARTS_SCREEN 0x19 /**< Screen: parts, or junk it. */
#define RACE_AMIGA_FIX_SCREEN	0x1a /**< Screen: fix it, or junk it. */
#define RACE_AMIGA_LUCK			0x4e /**< "Beginner's luck, punk!" */
#define RACE_AMIGA_GOOD			0x4f /**< "You ran a good race." */
#define RACE_AMIGA_JUMPED		0x50 /**< "Ya jumped the light" */
#define RACE_AMIGA_WALK			0x52 /**< "Take a walk, sucker." */
#define RACE_AMIGA_LOSE			0x53 /**< "You lose, sucker." */
#define RACE_AMIGA_CLOSE		0x54 /**< "Close, but no cigar" */
#define RACE_AMIGA_CHOKE		0x55 /**< "I knew you'd choke" */
#define RACE_AMIGA_GEARBOX		0x56 /**< "You just dropped ..." */
#define RACE_AMIGA_ENGINE		0x57 /**< "Blew your engine again" */
#define RACE_AMIGA_PINK_GEARBOX 0x58
#define RACE_AMIGA_PINK_ENGINE	0x59
#define RACE_AMIGA_PINK_LOST	0x5a /**< "You lose. Take a walk" */
#define RACE_AMIGA_PINK_TIRES	0x5b /**< "Blew your tires again?" */
#define RACE_AMIGA_SCRAP		0x5c /**< "is totaled. You get $" */
#define RACE_AMIGA_SLOW			0x5d /**< "Lucky you're so slow." */
#define RACE_AMIGA_SLOW_TIRES	0x5e /**< The same with tires. */
#define RACE_AMIGA_PAY			1	 /**< Event of the Fix it button. */
#define RACE_AMIGA_BUBBLE_TOP	0x49 /**< Row of the breakdowns. */

/*
 * Pictures and waits.
 */
#define RACE_AMIGA_CRASH	   4	/**< Picture: the crash. */
#define RACE_AMIGA_CRASH_TOP   0x12 /**< Its row. */
#define RACE_AMIGA_FAST		   5	/**< Picture: above 90 mph. */
#define RACE_AMIGA_FAST_LEFT   0x68
#define RACE_AMIGA_FAST_TOP	   0x1b
#define RACE_AMIGA_FAST_WAIT   12  /**< Retraces before it. */
#define RACE_AMIGA_TICKET	   125 /**< Picture: the ticket. */
#define RACE_AMIGA_TICKET_LOW  126 /**< Picture: below it. */
#define RACE_AMIGA_TICKET_LEFT 0x58
#define RACE_AMIGA_TICKET_EDGE 100	/**< Row between them. */
#define RACE_AMIGA_WRITE_LEFT  0x5e /**< Column of the ticket's texts. */
#define RACE_AMIGA_NAME_TOP	   0x68 /**< Row of the player's name. */
#define RACE_AMIGA_MODEL_TOP   0x83 /**< Row of the car's model. */
#define RACE_AMIGA_FINE_WAIT   250	/**< Units the ticket shows. */
#define RACE_AMIGA_PAID_WAIT   50	/**< Units after it, or in 0x51. */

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

static void race__amigaAddMoney(
	int32_t amount
);

static int16_t race__amigaWon(
	int16_t	 bet,
	uint16_t stake
);

static int16_t race__amigaFined(void);

static int16_t race__amigaCrashed(
	int16_t bet
);

static int16_t race__amigaTow(
	bool parts,
	bool tires
);

static void race__amigaCrashPicture(void);

static void race__amigaTicket(void);

static void race__amigaWrite(
	int			 top,
	const char * pText,
	int			 limit
);

static void race__amigaPicture(
	int	 picture,
	int	 left,
	int	 top,
	bool masked
);

static void race__amigaText(
	uint32_t offset,
	char *	 pText
);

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
 * \brief	Show the result of a race and settle the bet.
 *
 * \return	RACE_HOME, RACE_TOWED, RACE_STREET or RACE_JAILED.
 *
 * \details	Port of PC_1000_c613 (Amiga 53:047e), the partner of
 * 			race_result, with the same outcomes in the same order. All of
 * 			it shows on the empty screen the drive leaves, in palette 1
 * 			(AmigaSetScreen(4)). Mixed mode limits the wear of the parts
 * 			here, as the PC does.
 *
 ******************************************************************************/
int16_t race_amigaResult(void) {
	int16_t	 bet = exe_readS16(RACE_BET);
	uint16_t stake = exe_readU16(RACE_STAKE);
	uint16_t flags = exe_readU16(RACE_FLAGS);
	bool	 broke = flags == RACE_BROKE_ENGINE ||
		flags == RACE_BROKE_GEARBOX || flags == RACE_BROKE_BOTH;
	uint16_t car = exe_readU16(STATE_CAR);
	uint16_t gasAt = (uint16_t)(car + STATE_CAR_FUEL);
	bool	 drag = exe_readS16(RACE_KIND) == 0;
	bool	 pink = bet == RACE_BET_PINK;

	effects_amigaEngine(false);
	plat_selectPage(0);
	video_amigaSetStatusColors(1);
	screen_amigaBankroll();
	video_amigaSetScreen(4);

	if (!amiga_rules()) {
		race_limitWear();
	}

	exe_writeU16(RACE_WON, 0);
	exe_writeU16(RACE_CLEARED_A, 0);
	exe_writeU16(RACE_CLEARED_B, 0);
	exe_writeU16(RACE_CLEARED_C, 0);

	if (exe_readS16(RACE_VIEW_SET) != 0) {
		exe_writeU16(RACE_VIEW, 1);
	}

	if (*exe_data(RACE_TIRES_BLOWN) != 0) {
		exe_writeU16(RACE_FLAGS, (uint16_t)(flags | RACE_TIRES));
	}

	int16_t gas = drag ? RACE_GAS_DRAG : RACE_GAS_ROAD;
	int16_t left = exe_readS16(gasAt);

	exe_writeU16(gasAt, (uint16_t)(gas < left ? left - gas : 0));

	if ((exe_readU16(RACE_WON_FLAGS) & 1) != 0) {
		return race__amigaWon(bet, stake);
	}

	video_amigaSetPointer(6);

	if ((exe_readU16(RACE_FLAGS) & RACE_POLICE) != 0) {
		return race__amigaFined();
	}

	if (exe_readU16(RACE_FLAGS) == RACE_JUMPED) {
		music_amigaAllow(true);
		music_amigaResume();
		screen_amigaMessage(-RACE_AMIGA_JUMPED, 0);

		return RACE_STREET;
	}

	if (pink) {
		cars_destroyCar(car, 0);
		exe_writeU16(STATE_CAR, 0);
	}

	race__amigaAddMoney((int16_t)-stake);

	if (exe_readU16(RACE_FLAGS) == RACE_LOST) {
		int message = pink ? RACE_AMIGA_WALK : RACE_AMIGA_LOSE;

		music_amigaAllow(true);
		music_amigaResume();
		race_amigaShowTimes();

		if (exe_readS16(RACE_NO_DRIVER) != 0) {
			message = drag ? RACE_AMIGA_CLOSE : RACE_AMIGA_CHOKE;
		}

		screen_amigaMessage(message, 0);

		return pink ? RACE_TOWED : RACE_STREET;
	}

	if (!broke) {
		return race__amigaCrashed(bet);
	}

	if ((flags & RACE_ENGINE) != 0) {
		race_dropEngine();
		effects_amigaBreakdown();
		screen_amigaMessageAt(
			pink ? RACE_AMIGA_PINK_ENGINE : RACE_AMIGA_ENGINE,
			RACE_AMIGA_BUBBLE_TOP
		);
	} else {
		race_dropGearbox();
		effects_amigaBreakdown();
		screen_amigaMessageAt(
			pink ? RACE_AMIGA_PINK_GEARBOX : RACE_AMIGA_GEARBOX,
			RACE_AMIGA_BUBBLE_TOP
		);
	}

	return RACE_TOWED;
}

/** ****************************************************************************
 *
 * \brief	Change the player's money and show it.
 *
 * \param	amount			Dollars to add.
 *
 * \details	AddMoney (Amiga 2:015c).
 *
 ******************************************************************************/
static void race__amigaAddMoney(
	int32_t amount
) {
	int32_t money = (int32_t)exe_readU32(STATE_MONEY) + amount;

	exe_writeU32(STATE_MONEY, (uint32_t)money);
	screen_amigaBankroll();
}

/** ****************************************************************************
 *
 * \brief	The player won: the times, the bet, the opponent's car.
 *
 * \param	bet				The bet taken.
 * \param	stake			Dollars bet.
 *
 * \return	RACE_TOWED when the tires blew and could not be paid for,
 * 			else RACE_HOME for pink slips and RACE_STREET otherwise.
 *
 * \details	Part of PC_1000_c613 (Amiga 53:047e).
 *
 ******************************************************************************/
static int16_t race__amigaWon(
	int16_t	 bet,
	uint16_t stake
) {
	int message;

	exe_writeU16(RACE_WON, 1);
	video_amigaSetPointer(5);

	if (exe_readS16(RACE_NO_DRIVER) == 0 || exe_readS16(RACE_KIND) == 0) {
		music_amigaAllow(true);
		music_amigaResume();
	} else {
		music_amigaStartRace();
	}

	race_amigaShowTimes();

	if (exe_readS16(RACE_NO_DRIVER) == 0) {
		message = amiga_readU16(
			RACE_AMIGA_HUNK, RACE_AMIGA_WINS + 2 * (uint32_t)bet
		);
	} else {
		message = exe_readS16(RACE_KIND) == 0 ? RACE_AMIGA_LUCK
											  : RACE_AMIGA_GOOD;
	}

	screen_amigaMessage(message, 0);
	race__amigaAddMoney((int16_t)stake);

	if (bet == RACE_BET_PINK) {
		race_takeCar();
	}

	if ((exe_readU16(RACE_FLAGS) & RACE_TIRES) != 0 && race_newTires() != 0) {
		return RACE_TOWED;
	}

	return bet == RACE_BET_PINK ? RACE_HOME : RACE_STREET;
}

/** ****************************************************************************
 *
 * \brief	Stopped by the police: the ticket and the fine.
 *
 * \return	RACE_STREET, or RACE_JAILED when the money does not cover the
 * 			fine.
 *
 * \details	Part of PC_1000_c613 (Amiga 53:047e). The fine is that of
 * 			race__fined. PC_1000_bf94 leaves 57:1544 at 0, so the
 * 			original draws the fine, message 0x51 and the new bankroll
 * 			without ever showing them (seen in Copperline): only the
 * 			ticket and the waits remain. The street sets it again.
 *
 ******************************************************************************/
static int16_t race__amigaFined(void) {
	int16_t fine = 0;
	int16_t speed = exe_readS16(RACE_SPEED);

	effects_amigaSiren(false);
	music_amigaAllow(true);
	music_amigaResume();
	race__amigaTicket();

	if ((exe_readU16(RACE_FLAGS) & RACE_TIRES) != 0) {
		fine = race_newTires();
	}

	if (speed >= RACE_FINE_HIGH) {
		fine += RACE_FINE_3;
	} else if (speed >= RACE_FINE_MID) {
		fine += RACE_FINE_2;
	} else {
		fine += RACE_FINE_1;
	}

	screen_amigaWaitStatus(RACE_AMIGA_FINE_WAIT);

	int32_t money = (int32_t)exe_readU32(STATE_MONEY);

	bool jailed = money < fine;

	money += jailed ? -(int16_t)money : -fine;
	exe_writeU32(STATE_MONEY, (uint32_t)money);
	screen_amigaWaitStatus(RACE_AMIGA_PAID_WAIT);

	return jailed ? RACE_JAILED : RACE_STREET;
}

/** ****************************************************************************
 *
 * \brief	The player crashed (or lost with blown tires).
 *
 * \param	bet				The bet taken.
 *
 * \return	RACE_HOME or RACE_TOWED.
 *
 * \details	Part of PC_1000_c613 (Amiga 53:047e), the partner of
 * 			race__crashed with the same speeds and sums.
 *
 ******************************************************************************/
static int16_t race__amigaCrashed(
	int16_t bet
) {
	int16_t speed = exe_readS16(RACE_SPEED);
	bool	tires = (exe_readU16(RACE_FLAGS) & RACE_TIRES) != 0;

	race__amigaCrashPicture();
	music_amigaAllow(true);
	music_amigaResume();

	if (bet == RACE_BET_PINK) {
		screen_amigaMessage(
			tires ? RACE_AMIGA_PINK_TIRES : RACE_AMIGA_PINK_LOST, 0
		);

		if (tires) {
			(void)race_newTires();
		}

		return RACE_TOWED;
	}

	if (speed >= RACE_BAD_CRASH) {
		int16_t value = cars_destroyCar(exe_readU16(STATE_CAR), 0);
		int16_t scrap = (int16_t)(value / 10 + RACE_JUNK_BASE);

		exe_writeU16(STATE_CAR, 0);
		race__amigaAddMoney(scrap);
		screen_amigaMessage(RACE_AMIGA_SCRAP, scrap);

		return RACE_TOWED;
	}

	if (speed >= RACE_SLOW_CRASH) {
		return race__amigaTow(speed >= RACE_MID_CRASH, tires);
	}

	screen_amigaMessage(tires ? RACE_AMIGA_SLOW_TIRES : RACE_AMIGA_SLOW, 0);

	if (tires) {
		(void)race_newTires();

		return RACE_TOWED;
	}

	return RACE_HOME;
}

/** ****************************************************************************
 *
 * \brief	The tow truck: pay for the repair or junk the car.
 *
 * \param	parts			The car needs parts (faster than 60 mph).
 * \param	tires			The tires blew too ("Plus tires !").
 *
 * \return	RACE_HOME after paying, RACE_TOWED after junking.
 *
 * \details	Part of PC_1000_c613 (Amiga 53:047e), the partner of
 * 			race__tow. There is no button to pay without the money.
 *
 ******************************************************************************/
static int16_t race__amigaTow(
	bool parts,
	bool tires
) {
	int16_t range = parts ? RACE_PARTS_RANGE : RACE_FIX_RANGE;
	int16_t cost = (int16_t)(random_next(range) + RACE_TOW_BASE);
	char	format[RACE_AMIGA_TEXT_MAX];
	char	price[RACE_AMIGA_TEXT_MAX];
	char	plus[RACE_AMIGA_TEXT_MAX] = "";

	race__amigaText(parts ? RACE_AMIGA_PARTS : RACE_AMIGA_REPAIR, format);
	race_amigaAmount(format, cost, price, sizeof price);

	if (tires) {
		race__amigaText(RACE_AMIGA_PLUS_TIRES, plus);
	}

	const char * const pParts[3] = { NULL, price, plus };
	bool			   canPay = (int32_t)exe_readU32(STATE_MONEY) >= cost;
	int16_t			   event = screen_amigaTow(
		   parts ? RACE_AMIGA_PARTS_SCREEN : RACE_AMIGA_FIX_SCREEN,
		parts ? pParts : pParts + 1,
		parts ? 3 : 2,
		canPay
	);

	if (event == RACE_AMIGA_PAY) {
		race__amigaAddMoney(-cost);

		if (tires) {
			(void)race_newTires();
		}

		return RACE_HOME;
	}

	race__amigaAddMoney(
		race_amigaSalePrice(exe_readS16(exe_readU16(STATE_CAR)))
	);
	exe_writeU16(STATE_CAR, 0);

	return RACE_TOWED;
}

/** ****************************************************************************
 *
 * \brief	Show the crash.
 *
 * \details	Port of PC_1000_c1d8 (Amiga 53:01fa), the partner of
 * 			race__crashPicture. Above 90 mph one more picture follows.
 *
 ******************************************************************************/
static void race__amigaCrashPicture(void) {
	effects_amigaCrash();
	race__amigaPicture(RACE_AMIGA_CRASH, 0, RACE_AMIGA_CRASH_TOP, true);

	if (exe_readS16(RACE_SPEED) > RACE_FAST_CRASH) {
		screen_amigaWaitRetraces(RACE_AMIGA_FAST_WAIT);
		race__amigaPicture(
			RACE_AMIGA_FAST, RACE_AMIGA_FAST_LEFT, RACE_AMIGA_FAST_TOP, true
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Show the ticket with the player's name and car.
 *
 * \details	Port of PC_1000_bf94 (Amiga 53:0126), the partner of
 * 			race__ticket.
 *
 ******************************************************************************/
static void race__amigaTicket(void) {
	const lib_Resource * pTicket =
		lib_get(lib_indexFromAmigaId(RACE_AMIGA_TICKET));

	if (!pTicket) {
		return;
	}

	uint16_t	 car = exe_readU16(STATE_CAR);
	int			 lines;
	int			 limit = pTicket->width - 8;
	int			 model = exe_readS16((uint16_t)(car + STATE_CAR_MODEL));
	const char * pModel = hotdata_amigaAd(model, &lines);

	race__amigaPicture(
		RACE_AMIGA_TICKET,
		RACE_AMIGA_TICKET_LEFT,
		RACE_AMIGA_TICKET_EDGE - pTicket->height,
		false
	);
	race__amigaPicture(
		RACE_AMIGA_TICKET_LOW, 0, RACE_AMIGA_TICKET_EDGE, false
	);
	video_amigaUiColors(11);
	race__amigaWrite(RACE_AMIGA_NAME_TOP, exe_text(STATE_PLAYER_NAME), limit);
	race__amigaWrite(RACE_AMIGA_MODEL_TOP, pModel, limit);
}

/** ****************************************************************************
 *
 * \brief	Write a text on the ticket, cut to a width.
 *
 * \param	top				Row of the text.
 * \param	pText			The text.
 * \param	limit			Its greatest width.
 *
 * \details	Port of 53:00c2.
 *
 ******************************************************************************/
static void race__amigaWrite(
	int			 top,
	const char * pText,
	int			 limit
) {
	char   text[RACE_AMIGA_TEXT_MAX];
	size_t length;

	snprintf(text, sizeof text, "%s", pText);
	length = strlen(text);

	while (length > 0 && screen_amigaText(-1, 0, text, 0) > limit) {
		text[--length] = 0;
	}

	screen_amigaText(RACE_AMIGA_WRITE_LEFT, top, text, globals_textColor);
}

/** ****************************************************************************
 *
 * \brief	Draw a picture.
 *
 * \param	picture			Picture number.
 * \param	left			First column.
 * \param	top				First row.
 * \param	masked			Color 0 is see-through.
 *
 ******************************************************************************/
static void race__amigaPicture(
	int	 picture,
	int	 left,
	int	 top,
	bool masked
) {
	int index = lib_indexFromAmigaId(picture);

	if (!masked) {
		plat_drawImage(screen_resourceImage(index), left, top);

		return;
	}

	plat_ImageHandle image = screen_amigaMasked(index);

	plat_drawImage(image, left, top);
	plat_imageDestroy(image);
}

/** ****************************************************************************
 *
 * \brief	Put a sum in place of the first 3 digits after a "$".
 *
 * \param	pText			The text with "$123".
 * \param	amount			The dollars.
 * \param	pBuffer			Receives the new text.
 * \param	size			Its size in bytes.
 *
 * \details	Port of 53:0432. A shorter sum leaves spaces.
 *
 ******************************************************************************/
void race_amigaAmount(
	const char * pText,
	int			 amount,
	char *		 pBuffer,
	size_t		 size
) {
	size_t before = strcspn(pText, "$");

	if (strlen(pText) < before + 4) {
		snprintf(pBuffer, size, "%s", pText);

		return;
	}

	snprintf(
		pBuffer,
		size,
		"%.*s$%-3d%s",
		(int)before,
		pText,
		amount,
		pText + before + 4
	);
}

/** ****************************************************************************
 *
 * \brief	Show the times of the race.
 *
 * \details	Port of PC_1000_c497 (Amiga 53:0282), the partner of
 * 			FUN_1000_c497 (race__showTimes). The time in tenths of a
 * 			second (race_tenths; mixed mode has the PC's) is
 * 			printed as time / 10 "." time % 10 with the Amiga's formats
 * 			("Your``winning``time %d.%d sec.,`avg. speed %2d mph" and
 * 			"Congratulations !", or "In %d.%d sec you covered only
 * 			%2d%%" and "of the distance. Your avg. speed %2d mph.").
 * 			The lines go into the PC's line buffers. Screen 0x18 is
 * 			opened and closed at once, so its panel stays.
 *
 ******************************************************************************/
void race_amigaShowTimes(void) {
	char	format[RACE_AMIGA_TEXT_MAX];
	int32_t time = race_tenths();
	int16_t seconds = (int16_t)(time / 10);
	int16_t tenths = (int16_t)(time % 10);
	char *	pLine1 = (char *)exe_data(RACE_LINE_1);
	char *	pLine2 = (char *)exe_data(RACE_LINE_2);

	if (exe_readS16(RACE_WON) != 0) {
		race__amigaText(RACE_AMIGA_FMT_WON, format);
		snprintf(
			pLine1,
			RACE_LINE_1_SIZE,
			format,
			seconds,
			tenths,
			exe_readS16(DRIVING_AVERAGE_SPEED)
		);
		race__amigaText(RACE_AMIGA_CONGRAT, format);
		snprintf(pLine2, RACE_LINE_2_SIZE, "%s", format);
	} else {
		race__amigaText(RACE_AMIGA_FMT_LOST, format);
		snprintf(
			pLine1,
			RACE_LINE_1_SIZE,
			format,
			seconds,
			tenths,
			exe_readS16(DRIVING_COVERED)
		);
		race__amigaText(RACE_AMIGA_FMT_LOST_2, format);
		snprintf(
			pLine2,
			RACE_LINE_2_SIZE,
			format,
			exe_readS16(DRIVING_AVERAGE_SPEED)
		);
	}

	const char * const pTexts[2] = { pLine1, pLine2 };

	screen_amigaOpen(RACE_AMIGA_TIMES, pTexts, 2, 0);
}

/** ****************************************************************************
 *
 * \brief	What a car fetches when it is sold to the tow truck.
 *
 * \param	price			The car's price.
 *
 * \return	price * 4 / 10.
 *
 * \details	Part of PC_1000_c613 (Amiga 53:0a64), the partner of the
 * 			8087 code in race__tow (0.4 times the price). The product is
 * 			a word (asl.w): a price above 8191 wraps, as in the original.
 *
 ******************************************************************************/
int16_t race_amigaSalePrice(
	int16_t price
) {
	return (int16_t)((int16_t)(price * 4) / 10);
}

/** ****************************************************************************
 *
 * \brief	Copy a text of the Amiga data hunk.
 *
 * \param	offset			Offset of the text in hunk 57.
 * \param	pText			Receives it, RACE_AMIGA_TEXT_MAX bytes; cut
 * 							there and always ended with a NUL.
 *
 ******************************************************************************/
static void race__amigaText(
	uint32_t offset,
	char *	 pText
) {
	int length = 0;

	while (length < RACE_AMIGA_TEXT_MAX - 1) {
		const uint8_t * pByte =
			amiga_data(RACE_AMIGA_HUNK, offset + (uint32_t)length, 1);

		if (!pByte || *pByte == 0) {
			break;
		}

		pText[length] = (char)*pByte;
		length++;
	}

	pText[length] = 0;
}
