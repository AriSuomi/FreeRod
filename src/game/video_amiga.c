/** ****************************************************************************
 *
 * \file	video_amiga.c
 *
 * \brief	Amiga mode: screen colors, palette fades and car paint.
 *
 * \details	Port of the color half of the Amiga display module (hunk 8,
 * 			docs/amiga.md A5). The Amiga screen has 32 color registers
 * 			(12-bit 0x0RGB) and shows 64 colors in Extra Half-Brite mode:
 * 			colors 32..63 are colors 0..31 at half brightness, so setting
 * 			a register sets two port colors. Registers 17..19 are also the
 * 			pointer sprite's colors.
 *
 * 			The palette tables in hunk 57 (+0x170e: 7 palettes of 32 words,
 * 			+0x18ce: 14 nine-shade paint ramps) are not constant: car paint
 * 			and a few screens write into them, and the fades read them, so
 * 			the port keeps a writable copy. Amiga addresses are hunk:offset
 * 			(docs/amiga.md); hunk 57 is the data hunk.
 *
 ******************************************************************************/

/*******************************************************************************
;
;	I N C L U D E S
;
;-----------------------------------------------------------------------------*/

#include "game/video.h"

#include "game/amiga.h"
#include "game/globals.h"
#include "game/input.h"
#include "game/screen.h"
#include "platform/platform.h"

/*******************************************************************************
;
;	D E F I N E S
;
;-----------------------------------------------------------------------------*/

#define VIDEO_AMIGA_HUNK		  57	 /**< The data hunk (A4 - 0x8000). */
#define VIDEO_AMIGA_TABLES		  0x170e /**< Palettes, then paint ramps. */
#define VIDEO_AMIGA_PALETTE_SIZE  32	 /**< Colors of a palette table. */
#define VIDEO_AMIGA_RAMP_COUNT	  14	 /**< Paint ramps at 57:0x18ce. */
#define VIDEO_AMIGA_RAMP_SIZE	  9		 /**< Shades of a paint ramp. */
#define VIDEO_AMIGA_PAINT_COLOR	  1		 /**< First color of the ramp. */
#define VIDEO_AMIGA_COLOR31		  31	 /**< The paint color of a screen. */
#define VIDEO_AMIGA_COLOR31_RESET 0x0bf	 /**< Its value between screens. */
#define VIDEO_AMIGA_FADE_STEPS	  16	 /**< Steps of AmigaFadePalette. */
#define VIDEO_AMIGA_BEST_START	  1000	 /**< AmigaNearestColor's start. */
#define VIDEO_AMIGA_HALF		  0x20	 /**< Index offset of half-brite. */
#define VIDEO_AMIGA_DOS_HZ		  50	 /**< dos.library Delay ticks a s. */

/** Words of the table copy: 7 palettes, then 14 ramps (to 57:0x19ca). */
#define VIDEO_AMIGA_TABLE_WORDS                       \
	(AMIGA_PALETTE_COUNT * VIDEO_AMIGA_PALETTE_SIZE + \
	 VIDEO_AMIGA_RAMP_COUNT * VIDEO_AMIGA_RAMP_SIZE)

/** First word of the paint ramps in the table copy (57:0x18ce). */
#define VIDEO_AMIGA_RAMPS \
	(AMIGA_PALETTE_COUNT * VIDEO_AMIGA_PALETTE_SIZE)

#define VIDEO_AMIGA_PAINT_TABLE	  0x42fc /**< Color 31 of a paint, words. */
#define VIDEO_AMIGA_STATUS_TABLE  0x15ae /**< Two status line colors. */
#define VIDEO_AMIGA_UI_TABLE	  0x1578 /**< UI color triples, 6 bytes. */
#define VIDEO_AMIGA_POINTER_TABLE 0x19d0 /**< Pointer records, 18 bytes. */
#define VIDEO_AMIGA_POINTER_SIZE  18	 /**< Bytes of a pointer record. */

/** Offset of color 17 in a pointer record (-0x16 + 17 * 2). */
#define VIDEO_AMIGA_POINTER_COLORS 0xc

#define VIDEO_AMIGA_POINTER_FIRST  17 /**< First pointer sprite color. */
#define VIDEO_AMIGA_POINTER_LAST   19 /**< Last pointer sprite color. */

#define VIDEO_AMIGA_CYCLE_PALETTE  2 /**< Palette of AmigaCycleColors. */
#define VIDEO_AMIGA_MANUAL_PLACE   7 /**< 57:0x451c: the manual question. */

/** Flag bits of AmigaSetScreen that choose a palette (bits 2..14). */
#define VIDEO_AMIGA_SCREEN_PALETTE_BITS 0x7ffc

/** Flag bits of AmigaSetScreen that reset the display (bits 0, 1, 15). */
#define VIDEO_AMIGA_SCREEN_RESET_BITS 0x8003

#define VIDEO_AMIGA_SCREEN_BLACK	  0x0001 /**< Fade to black first. */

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

/** 57:0x9aee: the paint of the car shown (set by 2c:06b0). */
int16_t video_amigaPaint;

/** Pointer record (57:0x19d0) of the last video_amigaSetPointer. */
int16_t video_amigaPointer = 2;

/** 57:0x1556..0x1557: status line colors (AmigaStatusColors). */
uint8_t video_amigaStatusColors[2];

/**
 * 57:0x1547: the third color AmigaUiColors chooses; what reads it is not
 * known yet (57:0x1545 and 0x1546 are globals_textColor and
 * globals_fillColor, decompiled/amiga/ds_map.tsv).
 */
uint8_t video_amigaUiColor3;

/** Writable copy of 57:0x170e..0x19ca: palettes and paint ramps. */
static uint16_t video__amigaTables[VIDEO_AMIGA_TABLE_WORDS];

/** The color registers 0..31 as GetRGB4 reads them. */
static uint16_t video__amigaColors[VIDEO_AMIGA_PALETTE_SIZE];

/** 57:0x19cc: palette AmigaNearestColor reads, -1 for the screen's. */
static int16_t video__amigaNearestPalette = -1;

/*******************************************************************************
;
;	S T A T I C   F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

static uint16_t * video__amigaPalette(
	int16_t number
);

static void video__amigaLoadColors(
	const uint16_t * pColors,
	int				 count
);

static int16_t video__amigaColorDistance(
	uint16_t  color,
	int16_t	  red,
	int16_t	  green,
	int16_t	  blue,
	int16_t * pHalf
);

/*******************************************************************************
;
;	F U N C T I O N   D E F I N I T I O N S
;
;-----------------------------------------------------------------------------*/

/** ****************************************************************************
 *
 * \brief	Get a palette table of the writable copy.
 *
 * \param	number			Palette 0..AMIGA_PALETTE_COUNT - 1.
 *
 * \return	Its 32 colors.
 *
 ******************************************************************************/
static uint16_t * video__amigaPalette(
	int16_t number
) {
	return &video__amigaTables[number * VIDEO_AMIGA_PALETTE_SIZE];
}

/** ****************************************************************************
 *
 * \brief	Load color registers from a table.
 *
 * \param	pColors			12-bit colors.
 * \param	count			Registers 0..count - 1 to load.
 *
 * \details	graphics.library LoadRGB4 on the screen's viewport.
 *
 ******************************************************************************/
static void video__amigaLoadColors(
	const uint16_t * pColors,
	int				 count
) {
	for (int index = 0; index < count; index++) {
		video_amigaSetColor((int16_t)index, pColors[index]);
	}
}

/** ****************************************************************************
 *
 * \brief	Length of dos.library Delay ticks in vertical blanks.
 *
 * \param	ticks			Ticks of 1/50 s.
 *
 * \return	Vertical blanks, rounded up, 0 for no ticks.
 *
 ******************************************************************************/
int16_t video_amigaDelayFrames(
	int16_t ticks
) {
	if (ticks <= 0) {
		return 0;
	}

	uint32_t rate = input_amigaFrameRate();

	return (int16_t)(((uint32_t)ticks * rate + VIDEO_AMIGA_DOS_HZ - 1) /
					 VIDEO_AMIGA_DOS_HZ);
}

/** ****************************************************************************
 *
 * \brief	Wait for dos.library Delay ticks.
 *
 * \param	ticks			Ticks of 1/50 s; 0 or less returns at once.
 *
 * \details	The port counts vertical blanks, rounded up.
 *
 ******************************************************************************/
void video_amigaDelay(
	int16_t ticks
) {
	int16_t frames = video_amigaDelayFrames(ticks);

	for (int16_t frame = 0; frame < frames; frame++) {
		input_amigaWaitFrame();
	}
}

/** ****************************************************************************
 *
 * \brief	Distance of a color to a 12-bit color or its half-brite.
 *
 * \param	color			The 12-bit color of a register.
 * \param	red				Red 0..15 to compare with.
 * \param	green			Green 0..15.
 * \param	blue			Blue 0..15.
 * \param	pHalf			Gets 0 when the color itself is nearer (or as
 * 							near), 0x20 when its half-brite is.
 *
 * \return	The smaller squared distance.
 *
 * \details	Port of AmigaColorDistance (Amiga 8:0c04). Word arithmetic.
 *
 ******************************************************************************/
static int16_t video__amigaColorDistance(
	uint16_t  color,
	int16_t	  red,
	int16_t	  green,
	int16_t	  blue,
	int16_t * pHalf
) {
	int16_t colorRed = (int16_t)((color & 0xf00) >> 8);
	int16_t colorGreen = (int16_t)((color & 0xf0) >> 4);
	int16_t colorBlue = (int16_t)(color & 0xf);
	int16_t full = (int16_t)((colorRed - red) * (colorRed - red) +
							 (colorGreen - green) * (colorGreen - green) +
							 (colorBlue - blue) * (colorBlue - blue));
	int16_t halfRed = (int16_t)(colorRed >> 1);
	int16_t halfGreen = (int16_t)(colorGreen >> 1);
	int16_t halfBlue = (int16_t)(colorBlue >> 1);
	int16_t half = (int16_t)((halfRed - red) * (halfRed - red) +
							 (halfGreen - green) * (halfGreen - green) +
							 (halfBlue - blue) * (halfBlue - blue));

	if (full <= half) {
		*pHalf = 0;

		return full;
	}

	*pHalf = VIDEO_AMIGA_HALF;

	return half;
}

/** ****************************************************************************
 *
 * \brief	Prepare the Amiga colors after amiga_load.
 *
 * \details	Copies the palette and ramp tables of hunk 57 and sets the
 * 			registers to black. Not in the original, whose tables are the
 * 			loaded data hunk.
 *
 ******************************************************************************/
void video_amigaInit(void) {
	for (int index = 0; index < VIDEO_AMIGA_TABLE_WORDS; index++) {
		video__amigaTables[index] = amiga_readU16(
			VIDEO_AMIGA_HUNK,
			(uint32_t)(VIDEO_AMIGA_TABLES + index * 2)
		);
	}

	for (int index = 0; index < VIDEO_AMIGA_PALETTE_SIZE; index++) {
		video_amigaSetColor((int16_t)index, 0);
	}

	video__amigaNearestPalette = -1;
	video_amigaPaint = 0;
}

/** ****************************************************************************
 *
 * \brief	Set one color register.
 *
 * \param	index			Register 0..31.
 * \param	color			12-bit 0x0RGB color.
 *
 * \details	Port of SetEgaPaletteEntry (Amiga 8:0000): graphics.library
 * 			SetRGB4 on the screen's viewport. Sets port color index and its
 * 			half-brite index + 32 (each component shifted right by one).
 *
 ******************************************************************************/
void video_amigaSetColor(
	int16_t	 index,
	uint16_t color
) {
	if (index < 0 || index >= VIDEO_AMIGA_PALETTE_SIZE) {
		return;
	}

	int red = (color >> 8) & 0xf;
	int green = (color >> 4) & 0xf;
	int blue = color & 0xf;

	video__amigaColors[index] = (uint16_t)(color & 0xfff);
	plat_setPaletteEntry(
		index,
		(uint8_t)(red * 0x11),
		(uint8_t)(green * 0x11),
		(uint8_t)(blue * 0x11)
	);
	plat_setPaletteEntry(
		index + VIDEO_AMIGA_HALF,
		(uint8_t)((red >> 1) * 0x11),
		(uint8_t)((green >> 1) * 0x11),
		(uint8_t)((blue >> 1) * 0x11)
	);
}

/** ****************************************************************************
 *
 * \brief	Set a color register for the rows below the split.
 *
 * \param	index			Register 0..31.
 * \param	color			12-bit 0x0RGB color.
 *
 * \details	A MOVE of the drive's copper list (Amiga 11:01a2); as
 * 			video_amigaSetColor with the half-brite index, for the rows
 * 			from plat_setSplit's on.
 *
 ******************************************************************************/
void video_amigaSetSplitColor(
	int16_t	 index,
	uint16_t color
) {
	if (index < 0 || index >= VIDEO_AMIGA_PALETTE_SIZE) {
		return;
	}

	int red = (color >> 8) & 0xf;
	int green = (color >> 4) & 0xf;
	int blue = color & 0xf;

	plat_setSplitEntry(
		index,
		(uint8_t)(red * 0x11),
		(uint8_t)(green * 0x11),
		(uint8_t)(blue * 0x11)
	);
	plat_setSplitEntry(
		index + VIDEO_AMIGA_HALF,
		(uint8_t)((red >> 1) * 0x11),
		(uint8_t)((green >> 1) * 0x11),
		(uint8_t)((blue >> 1) * 0x11)
	);
}

/** ****************************************************************************
 *
 * \brief	Read one color register.
 *
 * \param	index			Register 0..31.
 *
 * \return	Its 12-bit color, 0 outside 0..31.
 *
 * \details	graphics.library GetRGB4 on the screen's color map.
 *
 ******************************************************************************/
uint16_t video_amigaColor(
	int16_t index
) {
	if (index < 0 || index >= VIDEO_AMIGA_PALETTE_SIZE) {
		return 0;
	}

	return video__amigaColors[index];
}

/** ****************************************************************************
 *
 * \brief	Read a color of a palette table.
 *
 * \param	number			Palette 0..AMIGA_PALETTE_COUNT - 1.
 * \param	index			Color 0..31.
 *
 * \return	Its 12-bit color as the table holds it now, 0 when out of
 * 			range.
 *
 ******************************************************************************/
uint16_t video_amigaPaletteColor(
	int16_t number,
	int16_t index
) {
	if (number < 0 || number >= AMIGA_PALETTE_COUNT || index < 0 ||
		index >= VIDEO_AMIGA_PALETTE_SIZE) {
		return 0;
	}

	return video__amigaPalette(number)[index];
}

/** ****************************************************************************
 *
 * \brief	Rotate colors 20, 3 and 8 of palette 2 and show them.
 *
 * \details	Port of AmigaCycleColors (Amiga 8:005a), called from the wait
 * 			loop of AskManualQuestion: 8 gets 3, 3 gets 20, 20 gets 8.
 *
 ******************************************************************************/
void video_amigaCycleColors(void) {
	uint16_t * pPalette = video__amigaPalette(VIDEO_AMIGA_CYCLE_PALETTE);
	uint16_t   color8 = pPalette[8];

	pPalette[8] = pPalette[3];
	pPalette[3] = pPalette[20];
	pPalette[20] = color8;
	video_amigaSetColor(20, color8);
	video_amigaSetColor(3, pPalette[3]);
	video_amigaSetColor(8, pPalette[8]);
}

/** ****************************************************************************
 *
 * \brief	Paint the car: copy a paint ramp to colors 1..9.
 *
 * \param	paint			Paint ramp 0..13.
 *
 * \details	Port of SetCarPaint (Amiga 8:0098): writes the 9 shades into
 * 			colors 1..9 of palette 0 and into the registers. The PC's
 * 			SetCarPaint (1000:67cf) sets EGA entries 6, 7, 8 and 12.
 *
 ******************************************************************************/
void video_amigaSetCarPaint(
	int16_t paint
) {
	if (paint < 0 || paint >= VIDEO_AMIGA_RAMP_COUNT) {
		return;
	}

	const uint16_t * pRamp =
		&video__amigaTables[VIDEO_AMIGA_RAMPS + paint * VIDEO_AMIGA_RAMP_SIZE];
	uint16_t * pPalette = video__amigaPalette(0);

	for (int16_t shade = 0; shade < VIDEO_AMIGA_RAMP_SIZE; shade++) {
		int16_t color = (int16_t)(shade + VIDEO_AMIGA_PAINT_COLOR);

		pPalette[color] = pRamp[shade];
		video_amigaSetColor(color, pRamp[shade]);
	}
}

/** ****************************************************************************
 *
 * \brief	Set color 31 of palette 0 (the table only).
 *
 * \param	color			12-bit color.
 *
 * \details	Port of AmigaSetColor31 (Amiga 8:00e4).
 *
 ******************************************************************************/
void video_amigaSetColor31(
	uint16_t color
) {
	video__amigaPalette(0)[VIDEO_AMIGA_COLOR31] = color;
}

/** ****************************************************************************
 *
 * \brief	Reset color 31 of palette 0 to 0x0bf (the table only).
 *
 * \details	Port of AmigaResetColor31 (Amiga 8:00f2).
 *
 ******************************************************************************/
void video_amigaResetColor31(void) {
	video__amigaPalette(0)[VIDEO_AMIGA_COLOR31] = VIDEO_AMIGA_COLOR31_RESET;
}

/** ****************************************************************************
 *
 * \brief	Set colors 6 and 7 of palette 1 to shades 2 and 3 of a paint.
 *
 * \param	paint			Paint ramp 0..13.
 *
 * \details	Port of FUN_000900fa (Amiga 8:00fa); the table only. Callers
 * 			not looked at yet.
 *
 ******************************************************************************/
void video_amigaPaintColors6And7(
	int16_t paint
) {
	if (paint < 0 || paint >= VIDEO_AMIGA_RAMP_COUNT) {
		return;
	}

	const uint16_t * pRamp =
		&video__amigaTables[VIDEO_AMIGA_RAMPS + paint * VIDEO_AMIGA_RAMP_SIZE];

	video__amigaPalette(1)[6] = pRamp[2];
	video__amigaPalette(1)[7] = pRamp[3];
}

/** ****************************************************************************
 *
 * \brief	Set colors 8 and 9 of palette 1 to shades 2 and 3 of a paint.
 *
 * \param	paint			Paint ramp 0..13.
 *
 * \details	Port of FUN_0009011e (Amiga 8:011e); the table only. Callers
 * 			not looked at yet.
 *
 ******************************************************************************/
void video_amigaPaintColors8And9(
	int16_t paint
) {
	if (paint < 0 || paint >= VIDEO_AMIGA_RAMP_COUNT) {
		return;
	}

	const uint16_t * pRamp =
		&video__amigaTables[VIDEO_AMIGA_RAMPS + paint * VIDEO_AMIGA_RAMP_SIZE];

	video__amigaPalette(1)[8] = pRamp[2];
	video__amigaPalette(1)[9] = pRamp[3];
}

/** ****************************************************************************
 *
 * \brief	Set colors 8 and 9 of palette 1 to grey 0x333 and 0xddd.
 *
 * \details	Port of PC_1000_8d9c (Amiga 8:0142), the Amiga partner of
 * 			FUN_1000_8d9c: writes the table and the registers. The PC
 * 			sets EGA entries 12 and 3 from a table instead.
 *
 ******************************************************************************/
void video_amigaGreyColors8And9(void) {
	video__amigaPalette(1)[8] = 0x333;
	video_amigaSetColor(8, 0x333);
	video__amigaPalette(1)[9] = 0xddd;
	video_amigaSetColor(9, 0xddd);
}

/** ****************************************************************************
 *
 * \brief	Fade the shown colors to black.
 *
 * \details	Port of AmigaFadeToBlack (Amiga 8:016a): reads the 32
 * 			registers, then, from the brightest component down, lowers
 * 			every component at that level by one and loads the registers
 * 			after a vertical blank, until all are black. So a fade takes
 * 			as many frames as the brightest component (at most 15).
 *
 ******************************************************************************/
void video_amigaFadeToBlack(void) {
	uint16_t colors[VIDEO_AMIGA_PALETTE_SIZE];
	uint16_t level = 0;

	for (int index = 0; index < VIDEO_AMIGA_PALETTE_SIZE; index++) {
		uint16_t color = video__amigaColors[index];

		colors[index] = color;

		for (int shift = 0; shift <= 8; shift += 4) {
			uint16_t component = (color >> shift) & 0xf;

			if (component > level) {
				level = component;
			}
		}
	}

	while (level != 0) {
		for (int index = 0; index < VIDEO_AMIGA_PALETTE_SIZE; index++) {
			for (int shift = 0; shift <= 8; shift += 4) {
				uint16_t mask = (uint16_t)(0xf << shift);

				if ((colors[index] & mask) == (uint16_t)(level << shift)) {
					colors[index] = (uint16_t)((colors[index] & ~mask) |
											   ((level - 1) << shift));
				}
			}
		}

		screen_amigaWaitRetraces(1);
		video__amigaLoadColors(colors, VIDEO_AMIGA_PALETTE_SIZE);
		level--;
	}
}

/** ****************************************************************************
 *
 * \brief	Fade from one palette to another.
 *
 * \param	from			Palette to start from, negative for black.
 * \param	to				Palette to end at; negative fades the shown
 * 							colors to black instead.
 * \param	delay			dos.library Delay ticks (1/50 s) after each
 * 							step.
 *
 * \details	Port of AmigaFadePalette (Amiga 8:0282): 16 steps, each
 * 			moving every component one level towards the target, then a
 * 			vertical blank, the registers loaded and the delay. The start
 * 			colors are never shown themselves: the first step is.
 *
 ******************************************************************************/
void video_amigaFadePalette(
	int16_t from,
	int16_t to,
	int16_t delay
) {
	if (to < 0) {
		video_amigaFadeToBlack();

		return;
	}

	uint16_t		 colors[VIDEO_AMIGA_PALETTE_SIZE];
	const uint16_t * pTarget = video__amigaPalette(to);

	for (int index = 0; index < VIDEO_AMIGA_PALETTE_SIZE; index++) {
		colors[index] = from >= 0 ? video__amigaPalette(from)[index] : 0;
	}

	for (int step = 0; step < VIDEO_AMIGA_FADE_STEPS; step++) {
		for (int index = 0; index < VIDEO_AMIGA_PALETTE_SIZE; index++) {
			uint16_t color = colors[index];
			uint16_t target = pTarget[index];

			if (color == target) {
				continue;
			}

			for (int shift = 8; shift >= 0; shift -= 4) {
				uint16_t mask = (uint16_t)(0xf << shift);
				uint16_t unit = (uint16_t)(1 << shift);

				if ((color & mask) < (target & mask)) {
					color = (uint16_t)(color + unit);
				} else if ((color & mask) > (target & mask)) {
					color = (uint16_t)(color - unit);
				}
			}

			colors[index] = color;
		}

		screen_amigaWaitRetraces(1);
		video__amigaLoadColors(colors, VIDEO_AMIGA_PALETTE_SIZE);
		video_amigaDelay(delay);
	}
}

/** ****************************************************************************
 *
 * \brief	Fade in a palette from black.
 *
 * \param	number			Palette 0..AMIGA_PALETTE_COUNT - 1.
 *
 * \details	Port of AmigaFadeIn (Amiga 8:042a): AmigaFadePalette(-1,
 * 			number, 0).
 *
 ******************************************************************************/
void video_amigaFadeIn(
	int16_t number
) {
	video_amigaFadePalette(-1, number, 0);
}

/** ****************************************************************************
 *
 * \brief	Choose the status line colors for a palette.
 *
 * \param	number			Palette 0..AMIGA_PALETTE_COUNT - 1.
 *
 * \details	Port of AmigaStatusColors (Amiga 8:0442): the colors of the
 * 			palette nearest to the words at 57:0x15ae and 0x15b0 go to
 * 			video_amigaStatusColors.
 *
 ******************************************************************************/
void video_amigaSetStatusColors(
	int16_t number
) {
	video__amigaNearestPalette = number;
	video_amigaStatusColors[0] = (uint8_t)video_amigaNearestColor(
		amiga_readU16(VIDEO_AMIGA_HUNK, VIDEO_AMIGA_STATUS_TABLE)
	);
	video_amigaStatusColors[1] = (uint8_t)video_amigaNearestColor(
		amiga_readU16(VIDEO_AMIGA_HUNK, VIDEO_AMIGA_STATUS_TABLE + 2)
	);
	video__amigaNearestPalette = -1;
}

/** ****************************************************************************
 *
 * \brief	Show a palette with its status line.
 *
 * \param	number			Palette 0..AMIGA_PALETTE_COUNT - 1.
 *
 * \details	Port of AmigaShowPalette (Amiga 8:0470): AmigaStatusColors,
 * 			InitStatusLine(57:0x1538, 190), ShowStatusTitle(57:0x15e8),
 * 			AmigaFadeIn. The two status line calls come with the Amiga
 * 			screens (A6) and are left out here.
 *
 ******************************************************************************/
void video_amigaShowPalette(
	int16_t number
) {
	video_amigaSetStatusColors(number);
	video_amigaFadeIn(number);
}

/** ****************************************************************************
 *
 * \brief	Set up the colors of a screen from its flags word.
 *
 * \param	flags			AmigaSetScreen flags: one of bits 2..14 picks the
 * 							palette, bit 0 fades to black first.
 *
 * \details	Part of AmigaSetScreen (Amiga 8:049a): the colors. Before the
 * 			palette it resets color 31 of palette 0; then the masked flags
 * 			(bits 2..14) must equal one bit:
 * 			0x4: ShowPalette(1); 0x8: color 31 = the paint's color
 * 			(57:0x42fc), ShowPalette(0); 0x10: ShowPalette(3);
 * 			0x20: status colors 2, status line, FadeIn(2); 0x40, 0x400:
 * 			ShowPalette(0); 0x80, 0x1000, 0x2000: status colors 0, status
 * 			line, FadeIn(0); 0x100: FadeIn(4); 0x200: FadeIn(5); 0x800:
 * 			FadeIn(0); 0x4000: FadeIn(6). Then, when bits 0, 1 or 15 are
 * 			set, bit 0 fades to black and the display buffers are reset.
 * 			Left out until the Amiga screens (A6): ShowStatus(-1,
 * 			57:0x19ce, 0) at the start, status outside 0x20, and the display
 * 			buffer reset.
 *
 ******************************************************************************/
void video_amigaSetScreen(
	uint16_t flags
) {
	uint16_t palette = flags & VIDEO_AMIGA_SCREEN_PALETTE_BITS;

	video_amigaResetColor31();

	switch (flags & VIDEO_AMIGA_SCREEN_PALETTE_BITS) {
		case 0x4:
			video_amigaShowPalette(1);
			break;

		case 0x8:
			video_amigaSetColor31(amiga_readU16(
				VIDEO_AMIGA_HUNK,
				(uint32_t)(VIDEO_AMIGA_PAINT_TABLE + video_amigaPaint * 2)
			));
			video_amigaShowPalette(0);
			break;

		case 0x10:
			video_amigaShowPalette(3);
			break;

		case 0x20:
			video_amigaSetStatusColors(2);
			plat_fillRect(0, 190, PLAT_WIDTH, 10, video_amigaStatusColors[1]);
			video_amigaFadeIn(2);
			break;

		case 0x40:
		case 0x400:
			video_amigaShowPalette(0);
			break;

		case 0x80:
		case 0x1000:
		case 0x2000:
			video_amigaSetStatusColors(0);
			plat_fillRect(0, 190, PLAT_WIDTH, 10, video_amigaStatusColors[1]);
			video_amigaFadeIn(0);
			break;

		case 0x100:
			video_amigaFadeIn(4);
			break;

		case 0x200:
			video_amigaFadeIn(5);
			break;

		case 0x800:
			video_amigaFadeIn(0);
			break;

		case 0x4000:
			video_amigaFadeIn(6);
			break;

		default:
			break;
	}

	/* InitStatusLine leaves its colors as the text and fill colors. */
	if ((palette != 0 && palette != 0x100 && palette != 0x200 &&
		 palette != 0x800 && palette != 0x4000) ||
		(flags & VIDEO_AMIGA_SCREEN_RESET_BITS) != 0) {
		globals_textColor = video_amigaStatusColors[0];
		globals_fillColor = video_amigaStatusColors[1];
	}

	if ((flags & VIDEO_AMIGA_SCREEN_RESET_BITS) != 0 &&
		(flags & VIDEO_AMIGA_SCREEN_BLACK) != 0) {
		video_amigaFadeToBlack();
	}
}

/** ****************************************************************************
 *
 * \brief	Center the pointer and set its colors.
 *
 * \param	number			Pointer 0..; not 0 centers the pointer, above
 * 							0 sets colors 17..19 from its record.
 *
 * \details	Part of AmigaSetPointer (Amiga 8:0b82): the colors, which
 * 			are words +0xc..+0x10 of the 18-byte record at 57:0x19d0 +
 * 			number * 18. The waits of screen_amiga.c draw the shape
 * 			(Intuition SetPointer) of the record chosen here. It stays
 * 			for every message and menu until the next call.
 *
 ******************************************************************************/
void video_amigaSetPointer(
	int16_t number
) {
	video_amigaPointer = number;

	if (number != 0) {
		input_amigaCenterPointer();
	}

	if (number > 0) {
		uint32_t record = VIDEO_AMIGA_POINTER_TABLE +
			(uint32_t)number * VIDEO_AMIGA_POINTER_SIZE +
			VIDEO_AMIGA_POINTER_COLORS;

		for (int16_t color = VIDEO_AMIGA_POINTER_FIRST;
			 color <= VIDEO_AMIGA_POINTER_LAST;
			 color++) {
			uint32_t offset =
				record + (uint32_t)(color - VIDEO_AMIGA_POINTER_FIRST) * 2;

			video_amigaSetColor(
				color,
				amiga_readU16(VIDEO_AMIGA_HUNK, offset)
			);
		}
	}

	screen_amigaWaitRetraces(1);
}

/** ****************************************************************************
 *
 * \brief	Find the screen color nearest to a 12-bit color.
 *
 * \param	color			12-bit 0x0RGB color.
 *
 * \return	Color index 0..63 (32..63: half-brite), 0 when every color is
 * 			skipped.
 *
 * \details	Port of AmigaNearestColor (Amiga 8:0ca0). Looks at colors
 * 			0..31, each also at half brightness, skipping the paint ramp
 * 			(1..9), the pointer (17..19) and on the manual question
 * 			(place 7) the cycling colors 3, 8 and 20. Reads the registers,
 * 			or a palette table while AmigaStatusColors sets 57:0x19cc. The
 * 			first exact match ends the search.
 *
 ******************************************************************************/
int16_t video_amigaNearestColor(
	uint16_t color
) {
	int16_t red = (int16_t)((color & 0xf00) >> 8);
	int16_t green = (int16_t)((color & 0xf0) >> 4);
	int16_t blue = (int16_t)(color & 0xf);
	int16_t best = VIDEO_AMIGA_BEST_START;
	int16_t result = 0;

	for (int16_t index = 0; index < VIDEO_AMIGA_PALETTE_SIZE; index++) {
		if (index >= VIDEO_AMIGA_POINTER_FIRST &&
			index <= VIDEO_AMIGA_POINTER_LAST) {
			continue;
		}

		if (index >= VIDEO_AMIGA_PAINT_COLOR &&
			index < VIDEO_AMIGA_PAINT_COLOR + VIDEO_AMIGA_RAMP_SIZE) {
			continue;
		}

		if (globals_place == VIDEO_AMIGA_MANUAL_PLACE &&
			(index == 20 || index == 3 || index == 8)) {
			continue;
		}

		uint16_t candidate =
			video__amigaNearestPalette == -1
			? video__amigaColors[index]
			: video__amigaPalette(video__amigaNearestPalette)[index];
		int16_t half;
		int16_t distance =
			video__amigaColorDistance(candidate, red, green, blue, &half);

		if (distance < best) {
			best = distance;
			result = (int16_t)(index + half);

			if (best == 0) {
				break;
			}
		}
	}

	return result;
}

/** ****************************************************************************
 *
 * \brief	Choose the three UI colors of a style entry.
 *
 * \param	entry			Entry of the table at 57:0x1578 (three 12-bit
 * 							colors each).
 *
 * \details	Port of AmigaUiColors (Amiga 8:0d9a): the screen colors
 * 			nearest to the entry's colors go to 57:0x1545..0x1547
 * 			(globals_textColor, globals_fillColor, video_amigaUiColor3).
 * 			The Amiga calls it where the PC sets a drawing style.
 *
 ******************************************************************************/
void video_amigaUiColors(
	int16_t entry
) {
	uint32_t offset = VIDEO_AMIGA_UI_TABLE + (uint32_t)entry * 6;

	globals_textColor = (uint8_t)video_amigaNearestColor(
		amiga_readU16(VIDEO_AMIGA_HUNK, offset)
	);
	globals_fillColor = (uint8_t)video_amigaNearestColor(
		amiga_readU16(VIDEO_AMIGA_HUNK, offset + 2)
	);
	video_amigaUiColor3 = (uint8_t)video_amigaNearestColor(
		amiga_readU16(VIDEO_AMIGA_HUNK, offset + 4)
	);
}
