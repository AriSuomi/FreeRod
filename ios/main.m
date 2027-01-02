/** ****************************************************************************
 *
 * \file	main.m
 *
 * \brief	The iPhone and iPad app: opens the setup screen.
 *
 * \details	The game's own main() is compiled as SDL_main (CMakeLists.txt).
 * 			The setup screen calls it when the player starts the game.
 *
 ******************************************************************************/

#import <UIKit/UIKit.h>

#include <string.h>
#include <unistd.h>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#import "SetupViewController.h"

/**
 * Make the app's storage the working directory: the game's files and saved
 * games are in the folders "original" and "saves" there.
 */
static void main__enterStorage(void) {
	NSURL * storage = [NSFileManager.defaultManager
		  URLForDirectory:NSApplicationSupportDirectory
				 inDomain:NSUserDomainMask
		appropriateForURL:nil
				   create:YES
					error:nil];

	if (storage == nil || chdir(storage.fileSystemRepresentation) != 0) {
		NSLog(@"no storage: %@", storage);
	}
}

/**
 * SDL calls this once the app runs. The screen stays when it returns.
 */
static int SDLCALL main__start(
	int	   argc,
	char * argv[]
) {
	main__enterStorage();

	/* Options of the game, for tests from Xcode or simctl. */
	if (argc > 1 && strncmp(argv[1], "--", 2) == 0) {
		exit(SDL_main(argc, argv));
	}

	[SetupViewController show];

	return 0;
}

int main(
	int	   argc,
	char * argv[]
) {
	return SDL_RunApp(argc, argv, main__start, NULL);
}
