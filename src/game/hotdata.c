/** ****************************************************************************
 *
 * \file	hotdata.c
 *
 * \brief	Loading of hot_data (game tables and texts) and hall_dat (the
 * 			hall of fame).
 *
 * \details	Both files are copied into the data segment kept by exe.c, at
 * 			the offsets the original read them to. The meaning of the
 * 			blocks is worked out with the code that uses them.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/hotdata.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h> /* snprintf only */
#include <string.h>

#include "game/amiga.h"
#include "game/state.h"
#include "game/exe.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define HOTDATA_AMIGA_POS	  844
#define HOTDATA_AMIGA_BOXES	  1156
#define HOTDATA_AMIGA_PLACES  1676 /**< Block 6: 6 bytes a model (57:5ae4). */
#define HOTDATA_AMIGA_BETS	  1832 /**< Blocks 7 to 9: 30 words. */
#define HOTDATA_AMIGA_DECALS  1892 /**< Block 9: 8 x 16 bytes (57:54b4). */
#define HOTDATA_AMIGA_LABELS  48   /**< First sticker text index. */
#define HOTDATA_AMIGA_NAMES	  26   /**< First opponent text index. */
#define HOTDATA_AMIGA_WHO	  10   /**< Bytes per opponent record. */
#define HOTDATA_AMIGA_INDEX	  2020
#define HOTDATA_AMIGA_TEXT	  2132
#define HOTDATA_AMIGA_SPACE	  2048
#define HOTDATA_AMIGA_MODELS  220 /**< After 22 opponent records. */
#define HOTDATA_AMIGA_SIZE	  14  /**< Bytes per model. */
#define HOTDATA_AMIGA_COUNT	  26  /**< Includes the King. */

#define HOTDATA_POWER		  0x7d68 /**< DS: u16[3][3], power of cars. */
#define HOTDATA_POWER_WORDS	  9
#define HOTDATA_MARGINS		  0x8bae /**< DS: s16[3][3], bet margins. */
#define HOTDATA_MARGINS_WORDS 9
#define HOTDATA_ODDS		  0x8dd8 /**< DS: s16[4][3], bet chances. */
#define HOTDATA_ODDS_WORDS	  12

#define HOTDATA_FILE		  "Hot_data" /**< Tables and texts. */
#define HOTDATA_BLOCKS		  13		 /**< Blocks in the file. */
#define HOTDATA_DESTINATIONS  0x4ea4	 /**< DS offset: where each goes. */
#define HOTDATA_SIZES		  0x4ebe	 /**< DS offset: size of each. */

#define HOTDATA_HALL_FILE	  "Hall_dat" /**< The hall of fame. */
#define HOTDATA_AMIGA_HALL	  "hall_dat" /**< The Amiga's hall of fame. */
#define HOTDATA_HALL_COUNT	  0x7646	 /**< DS offset: number of entries. */
#define HOTDATA_HALL_ENTRIES  0x82ca	 /**< DS offset: the entries. */
#define HOTDATA_HALL_ENTRY	  0x17		 /**< Bytes of an entry. */
#define HOTDATA_HALL_MAX	  10		 /**< Entries of the table. */
#define HOTDATA_HALL_MASK	  0x7f		 /**< Bits kept of each byte. */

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

static void hotdata__amigaRules(
	const uint8_t * pFile
);

static uint16_t hotdata__amigaFitted(
	unsigned bits
);

static void hotdata__amigaAdPrice(
	int			 model,
	const char * pEnd
);

static uint16_t hotdata__betAt(
	int word
);

/*******************************************************************************
;
;	D A T A
;
;-----------------------------------------------------------------------------*/
static char		hotdata__text[HOTDATA_AMIGA_SPACE];
static uint16_t hotdata__makes[HOTDATA_AMIGA_COUNT];
static uint16_t hotdata__starts[HOTDATA_AMIGA_COUNT];
static uint8_t	hotdata__lines[HOTDATA_AMIGA_COUNT];
static int16_t	hotdata__stickers[HOTDATA_AMIGA_STICKER_COUNT][6];
static uint16_t hotdata__stickerNames[HOTDATA_AMIGA_STICKER_COUNT];
static uint16_t hotdata__drivers[HOTDATA_AMIGA_DRIVER_COUNT][2];

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Load hot_data and the hall of fame.
 *
 * \retval	true	Loaded.
 * \retval	false	hot_data is missing or too short ("Data disc read
 * 					fail" in the original, which then ended the game).
 *
 * \details	Port of LoadHotData (1f38:6b79): 13 blocks, back to back in
 * 			the file, each read to the DS offset in the table at
 * 			DS:0x4ea4 with the size in the table at DS:0x4ebe. Then
 * 			LoadHallOfFame. The drive handling is not ported.
 *
 ******************************************************************************/
bool hotdata_load(void) {
	size_t			fileSize;
	const uint8_t * pFile =
		plat_loadFile(PLAT_FOLDER_PC, HOTDATA_FILE, &fileSize);

	if (!pFile) {
		plat_log("cannot read %s", HOTDATA_FILE);
		return false;
	}

	size_t position = 0;
	bool   complete = true;

	for (int block = 0; block < HOTDATA_BLOCKS && complete; block++) {
		uint16_t entry = (uint16_t)(block * 2);
		uint16_t destinationAt = (uint16_t)(HOTDATA_DESTINATIONS + entry);
		uint16_t sizeAt = (uint16_t)(HOTDATA_SIZES + entry);
		uint16_t destination = exe_readU16(destinationAt);
		uint16_t size = exe_readU16(sizeAt);

		complete = position + size <= fileSize &&
			(size_t)destination + size <= 0x10000;

		if (complete) {
			exe_noteWrite(destination, size);
			memcpy(exe_data(destination), pFile + position, size);
			position += size;
		}
	}

	plat_freeFile(pFile);

	if (!complete) {
		plat_log("%s: data disc read fail", HOTDATA_FILE);
		return false;
	}

	hotdata_loadHallOfFame();

	return true;
}

/** ****************************************************************************
 *
 * \brief	Load the hall of fame.
 *
 * \details	Port of LoadHallOfFame (1f38:6d09): a 16-bit count
 * 			(DS:0x7646), then that many 23-byte entries (DS:0x82ca).
 * 			The file is read from the saved games directory, where
 * 			fame_show writes it, else from the game files. Without the
 * 			file the hall of fame is empty. Afterwards bit 7
 * 			of every byte of the table is cleared (FUN_1f38_6cec). The
 * 			original ended the game on a short file; the port then keeps
 * 			the entries that are complete. The Amiga (47:0046) stores the
 * 			count big-endian; its disks hold no such file.
 *
 ******************************************************************************/
void hotdata_loadHallOfFame(void) {
	size_t			fileSize;
	bool			amiga = amiga_rules();
	const uint8_t * pFile = plat_readSave(
		amiga ? HOTDATA_AMIGA_HALL : HOTDATA_HALL_FILE, &fileSize
	);

	if (!pFile && !amiga) {
		pFile = plat_loadFile(PLAT_FOLDER_PC, HOTDATA_HALL_FILE, &fileSize);
	}

	exe_writeU16(HOTDATA_HALL_COUNT, 0);

	if (!pFile) {
		return;
	}

	uint16_t count = 0;

	if (fileSize >= 2) {
		count = amiga ? (uint16_t)(pFile[1] | (pFile[0] << 8))
					  : (uint16_t)(pFile[0] | (pFile[1] << 8));
	}

	if (count > HOTDATA_HALL_MAX) {
		count = HOTDATA_HALL_MAX;
	}

	if (count > (fileSize - 2) / HOTDATA_HALL_ENTRY && fileSize >= 2) {
		count = (uint16_t)((fileSize - 2) / HOTDATA_HALL_ENTRY);
	}

	uint8_t * pEntries = exe_data(HOTDATA_HALL_ENTRIES);
	size_t	  size = (size_t)count * HOTDATA_HALL_ENTRY;

	if (count > 0) {
		exe_noteWrite(HOTDATA_HALL_ENTRIES, (uint16_t)size);
		memcpy(pEntries, pFile + 2, size);
	}

	exe_writeU16(HOTDATA_HALL_COUNT, count);
	plat_freeFile(pFile);

	for (int index = 0; index < HOTDATA_HALL_MAX * HOTDATA_HALL_ENTRY;
		 index++) {
		pEntries[index] &= HOTDATA_HALL_MASK;
	}
}

/** ****************************************************************************
 *
 * \brief	Load the model fields used to generate Amiga classified ads.
 *
 * \return	True if all three classes can supply seven distinct cars.
 *
 * \details	Part of LoadHotData (Amiga 1:01f4). Block one holds the
 * 			level (byte +0) and the picture (word +4) of each opponent.
 * 			The blocks at 57:5478, 548a and 549c decide on bets and go to
 * 			the PC's places. Blocks two and three
 * 			start at 57:5534 and 57:56a0. Block six (57:5ae4) holds the
 * 			filler and the windshields of each model, unsigned, in the
 * 			place of the PC's STATE_MODEL_POS. Block nine holds the sticker
 * 			rectangles of 57:54b4, block ten their names. Keep the low
 * 			three kind bits where game_makeAd reads them. Repack the
 * 			fitted parts for cars_create and resolve the ad offsets in
 * 			block eleven. In mixed mode the levels, bets, prices, classes
 * 			and fitted parts of hotdata_load stay (hotdata__amigaRules), and
 * 			the ads name those prices (hotdata__amigaAdPrice).
 *
 ******************************************************************************/
bool hotdata_amigaLoadModels(void) {
	size_t			size;
	const uint8_t * pFile = amiga_loadFile("SR_data", 2, &size);

	int parts =
		HOTDATA_AMIGA_MODELS + HOTDATA_AMIGA_COUNT * HOTDATA_AMIGA_SIZE;
	int counts[3] = { 0 };

	if (!pFile) {
		return false;
	}
	if (size <= HOTDATA_AMIGA_TEXT ||
		size - HOTDATA_AMIGA_TEXT > HOTDATA_AMIGA_SPACE - 12) {
		plat_freeFile(pFile);
		return false;
	}

	memset(hotdata__text, 0, sizeof hotdata__text);
	memcpy(
		hotdata__text, pFile + HOTDATA_AMIGA_TEXT, size - HOTDATA_AMIGA_TEXT
	);
	memcpy(
		exe_data(STATE_MODEL_OFFSETS),
		pFile + HOTDATA_AMIGA_POS,
		HOTDATA_AMIGA_COUNT * 12
	);
	memcpy(
		exe_data(STATE_MODEL_HOTSPOTS),
		pFile + HOTDATA_AMIGA_BOXES,
		HOTDATA_AMIGA_COUNT * 20
	);
	memcpy(
		exe_data(STATE_MODEL_POS),
		pFile + HOTDATA_AMIGA_PLACES,
		HOTDATA_AMIGA_COUNT * 6
	);

	if (amiga_rules()) {
		hotdata__amigaRules(pFile);
	}
	for (int sticker = 0; sticker < HOTDATA_AMIGA_STICKER_COUNT; sticker++) {
		const uint8_t * pRecord = pFile + HOTDATA_AMIGA_DECALS + sticker * 16;
		const uint8_t * pName = pFile + HOTDATA_AMIGA_INDEX +
			2 * (HOTDATA_AMIGA_LABELS + sticker);
		unsigned name = (pName[0] << 8) | pName[1];

		if (name >= size - HOTDATA_AMIGA_TEXT) {
			plat_freeFile(pFile);
			return false;
		}
		hotdata__stickerNames[sticker] = (uint16_t)name;
		for (int field = 0; field < 6; field++) {
			hotdata__stickers[sticker][field] =
				(int16_t)((pRecord[field * 2] << 8) | pRecord[field * 2 + 1]);
		}
	}
	for (int driver = 0; driver < HOTDATA_AMIGA_DRIVER_COUNT; driver++) {
		const uint8_t * pRecord = pFile + driver * HOTDATA_AMIGA_WHO;
		const uint8_t * pName = pFile + HOTDATA_AMIGA_INDEX +
			2 * (HOTDATA_AMIGA_NAMES + driver);
		unsigned name = (pName[0] << 8) | pName[1];

		if (name >= size - HOTDATA_AMIGA_TEXT) {
			plat_freeFile(pFile);
			return false;
		}
		hotdata__drivers[driver][0] = (uint16_t)name;
		hotdata__drivers[driver][1] =
			(uint16_t)((pRecord[4] << 8) | pRecord[5]);
	}
	for (int index = 0; index < HOTDATA_AMIGA_COUNT; index++) {
		const uint8_t * pModel =
			pFile + HOTDATA_AMIGA_MODELS + index * HOTDATA_AMIGA_SIZE;
		int		 offset = index * STATE_MODEL_SIZE;
		unsigned bits = (pModel[4] << 8) | pModel[5];

		hotdata__makes[index] = (uint16_t)(bits & 0xf000);
		exe_writeU16(
			(uint16_t)(STATE_MODELS + offset + STATE_MODEL_BODY),
			(uint16_t)((pModel[12] << 8) | pModel[13])
		);
		const uint8_t * pIndex = pFile + HOTDATA_AMIGA_INDEX + 2 * index;
		unsigned		start = (pIndex[0] << 8) | pIndex[1];

		if (start >= size - HOTDATA_AMIGA_TEXT || !pModel[10] ||
			pModel[10] > 10 || (bits & 7) > 2 ||
			(bits >> 13) > 2 || ((bits >> 3) & 7) > 4) {
			plat_freeFile(pFile);
			return false;
		}
		/* Bound every continuation and the lookahead after each line. */
		const char * pNext = hotdata__text + start;
		const char * pEnd = hotdata__text + (size - HOTDATA_AMIGA_TEXT);
		for (int line = 0; line < pModel[10]; line++) {
			do {
				if (pNext >= pEnd) {
					plat_freeFile(pFile);
					return false;
				}
				pNext += strlen(pNext) + 1;
			} while (pNext < pEnd && *pNext == '+');
		}
		if (pNext > pEnd) {
			plat_freeFile(pFile);
			return false;
		}
		hotdata__starts[index] = (uint16_t)start;
		hotdata__lines[index] = pModel[10];
		if (!amiga_rules()) {
			hotdata__amigaAdPrice(index, pNext);
		}
		if (index < STATE_MODEL_COUNT) {
			int group = pModel[2] / 3;

			counts[group < 2 ? group : 2]++;
		}
		for (int field = 0; field < STATE_MODEL_SIZE; field += 2) {
			const uint8_t * pWord = pFile + parts + offset + field;

			exe_writeU16(
				(uint16_t)(STATE_MODEL_PARTS + offset + field),
				(uint16_t)((pWord[0] << 8) | pWord[1])
			);
		}
	}
	plat_freeFile(pFile);
	return counts[0] >= STATE_ADS_PER_SET && counts[1] >= STATE_ADS_PER_SET &&
		counts[2] >= STATE_ADS_PER_SET;
}

/** ****************************************************************************
 *
 * \brief	Store what SR_data says about the rules of the game.
 *
 * \param	pFile			The file, checked for its length.
 *
 * \details	Part of LoadHotData (Amiga 1:01f4): the level, skill and speed
 * 			lost in curves of each opponent, the three bet tables and the
 * 			class, price and fitted parts of each model. PC and
 * 			mixed mode have them from Hot_data.
 *
 ******************************************************************************/
static void hotdata__amigaRules(
	const uint8_t * pFile
) {
	const uint8_t * pBets = pFile + HOTDATA_AMIGA_BETS;

	for (int word = 0; word < HOTDATA_BET_WORDS; word++) {
		exe_writeU16(
			hotdata__betAt(word),
			(uint16_t)((pBets[word * 2] << 8) | pBets[word * 2 + 1])
		);
	}

	for (int driver = 0; driver < HOTDATA_AMIGA_DRIVER_COUNT; driver++) {
		memcpy(
			exe_data((uint16_t)(STATE_ADS + driver * STATE_AD_SIZE)),
			pFile + driver * HOTDATA_AMIGA_WHO,
			STATE_AD_DRIVER
		);
	}

	for (int index = 0; index < HOTDATA_AMIGA_COUNT; index++) {
		const uint8_t * pModel =
			pFile + HOTDATA_AMIGA_MODELS + index * HOTDATA_AMIGA_SIZE;
		uint16_t at = (uint16_t)(STATE_MODELS + index * STATE_MODEL_SIZE);
		unsigned bits = (pModel[4] << 8) | pModel[5];

		*exe_data((uint16_t)(at + STATE_MODEL_CLASS)) = pModel[2];
		exe_writeU16(at, (uint16_t)((pModel[0] << 8) | pModel[1]));
		exe_writeU16(
			(uint16_t)(at + STATE_MODEL_FITTED),
			hotdata__amigaFitted(bits)
		);
	}
}

/** ****************************************************************************
 *
 * \brief	Put the fitted parts of a model in the PC's order.
 *
 * \param	bits			Word +4 of the model in SR_data.
 *
 * \return	The word for STATE_MODEL_FITTED.
 *
 ******************************************************************************/
static uint16_t hotdata__amigaFitted(
	unsigned bits
) {
	return (uint16_t)(((bits >> 13) << 1) | ((bits & 0xc00) >> 6) |
					  ((bits & 0x300) >> 2) | ((bits & 7) << 8) |
					  ((bits & 0xf8) << 8));
}

/** ****************************************************************************
 *
 * \brief	Where a word of the three bet tables is.
 *
 * \param	word			0..HOTDATA_BET_WORDS - 1: the power of cars, the
 * 							margins, then the chances, as in the files.
 *
 * \return	Its DS offset.
 *
 ******************************************************************************/
static uint16_t hotdata__betAt(
	int word
) {
	int margins = HOTDATA_POWER_WORDS + HOTDATA_MARGINS_WORDS;

	if (word >= margins) {
		return (uint16_t)(HOTDATA_ODDS + (word - margins) * 2);
	}

	if (word >= HOTDATA_POWER_WORDS) {
		return (uint16_t)(HOTDATA_MARGINS + (word - HOTDATA_POWER_WORDS) * 2);
	}

	return (uint16_t)(HOTDATA_POWER + word * 2);
}

/** ****************************************************************************
 *
 * \brief	Get a word of the three bet tables, for --rules-test.
 *
 * \param	word			0..HOTDATA_BET_WORDS - 1.
 *
 * \return	The word.
 *
 ******************************************************************************/
int16_t hotdata_betWord(
	int word
) {
	return exe_readS16(hotdata__betAt(word));
}

/** ****************************************************************************
 *
 * \brief	Write the price of a model into its ad.
 *
 * \param	model			Model index.
 * \param	pEnd			End of the ad's strings.
 *
 * \details	Not in the original: for mixed mode, where a car costs what it
 * 			does on the PC ($475 for model 16, $575 on the Amiga). The price
 * 			is the last number after a dollar sign. An ad has no room for a
 * 			price with more or fewer digits and keeps its own then.
 *
 ******************************************************************************/
static void hotdata__amigaAdPrice(
	int			 model,
	const char * pEnd
) {
	uint16_t at = (uint16_t)(STATE_MODELS + model * STATE_MODEL_SIZE);
	size_t	 end = (size_t)(pEnd - hotdata__text);
	size_t	 first = end;
	char	 digits[8];
	int		 length = snprintf(digits, sizeof digits, "%d", exe_readS16(at));

	while (first > hotdata__starts[model] && hotdata__text[first - 1] != '$') {
		first--;
	}

	if (first == hotdata__starts[model]) {
		return; /* The King's car is not for sale. */
	}

	size_t last = first;

	while (last < end && hotdata__text[last] >= '0' &&
		   hotdata__text[last] <= '9') {
		last++;
	}

	if (length > 0 && last - first == (size_t)length) {
		memcpy(hotdata__text + first, digits, (size_t)length);
	}
}

/** ****************************************************************************
 *
 * \brief	Get a model's ad in the Amiga text block.
 *
 * \param	model			Model index.
 * \param	pLines			Number of printed lines.
 *
 * \return	First string of the ad.
 *
 ******************************************************************************/
const char * hotdata_amigaAd(
	int	  model,
	int * pLines
) {
	*pLines = hotdata__lines[model];
	return hotdata__text + hotdata__starts[model];
}

/** ****************************************************************************
 *
 * \brief	Read the original make mask before repacking the fitted parts.
 *
 * \param	model			Car model.
 *
 * \return	Bits 12 through 15 for compatibility tests.
 *
 * \details	LoadHotData (Amiga 1:01f4), model word at 57:5538.
 *
 ******************************************************************************/
uint16_t hotdata_amigaMakeMask(
	int model
) {
	return hotdata__makes[model];
}

/** ****************************************************************************
 *
 * \brief	Get the sheet and door rectangle of an Amiga sticker.
 *
 * \param	sticker			Sticker number, 1..8.
 *
 * \return	Six words: sheet x and y, width, height, door x and y.
 *
 * \details	Record at 57:54a4 + 16 * sticker (block nine of SR_data).
 *
 ******************************************************************************/
const int16_t * hotdata_amigaSticker(
	int sticker
) {
	return hotdata__stickers[sticker - 1];
}

/** ****************************************************************************
 *
 * \brief	Get the status line name of an Amiga sticker.
 *
 * \param	sticker			Sticker number, 1..8.
 *
 * \return	Text such as 'Hot Lips', including the quotes.
 *
 * \details	LoadHotData (Amiga 1:01f4) stores the address at
 *			57:54b0 + 16 * sticker; AmigaStickerElements (45:0cd6)
 *			makes it the label of event -30 - sticker on screen 12.
 *
 ******************************************************************************/
const char * hotdata_amigaStickerName(
	int sticker
) {
	return hotdata__text + hotdata__stickerNames[sticker - 1];
}

/** ****************************************************************************
 *
 * \brief	Get the name and the picture of an opponent.
 *
 * \param	index			Opponent, 0..21 (21: the car without a driver).
 * \param	pPicture		Receives the resource number of the driver.
 *
 * \return	The name shown on the status line.
 *
 * \details	LoadHotData (Amiga 1:01f4) stores the address of the name
 *			at +6 of the 10-byte record; the picture is the word +4.
 *
 ******************************************************************************/
const char * hotdata_amigaDriver(
	int	  index,
	int * pPicture
) {
	*pPicture = hotdata__drivers[index][1];
	return hotdata__text + hotdata__drivers[index][0];
}
