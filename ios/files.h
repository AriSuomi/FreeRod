/** ****************************************************************************
 *
 * \file	files.h
 *
 * \brief	The original files of the game, in the app's own storage.
 *
 * \details	All paths are relative to the working directory, which is the
 * 			app's storage (main.m). The files go to the folders that the
 * 			game reads without options: original and original/Amiga.
 *
 ******************************************************************************/

#ifndef IOS_FILES_H_INCLUDED
#define IOS_FILES_H_INCLUDED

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

#define FILES_MAX_SIZE ((size_t)8 * 1024 * 1024) /**< No game file is larger. */

/*******************************************************************************
;
;	T Y P E S
;
;-----------------------------------------------------------------------------*/

/**
 * The versions of the game.
 */
typedef enum files_version_tag {
	FILES_DOS,
	FILES_AMIGA,
	FILES_VERSIONS
} files_Version;

/**
 * Which versions an import had files of.
 */
typedef struct files_found_tag {
	bool versions[FILES_VERSIONS]; /**< By files_Version. */
} files_Found;

/*******************************************************************************
;
;	F U N C T I O N S
;
;-----------------------------------------------------------------------------*/

bool files_isGameFile(
	const char * pName
);

int files_missing(
	files_Version version,
	char *		  pNames,
	size_t		  size
);

bool files_store(
	const char *	pName,
	const uint8_t * pData,
	size_t			size,
	files_Found *	pFound
);

bool files_importZip(
	const uint8_t * pZip,
	size_t			size,
	files_Found *	pFound
);

#endif // IOS_FILES_H_INCLUDED
