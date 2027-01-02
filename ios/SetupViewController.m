/** ****************************************************************************
 *
 * \file	SetupViewController.m
 *
 * \brief	The screen before the game: copies the player's game files into
 * 			the app and starts the game.
 *
 ******************************************************************************/

#import "SetupViewController.h"

#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#include "files.h"

/** Folders below the chosen one that are searched, one in another. */
static const NSUInteger setup__maxDepth = 4;

/** Larger files are not read as ZIP files. */
static const unsigned long long setup__maxZipSize = 256ULL * 1024 * 1024;

/** Room for the names of all missing files. */
#define SETUP_NAMES 256

/** main() returns this when the game did not start; see main.c. */
#define SETUP_NOT_STARTED 1

static UIWindow * setup__window; /**< The window, while it is shown. */

@interface SetupViewController () <UIDocumentPickerDelegate>
@end

@implementation SetupViewController {
	UILabel *  status;
	UIButton * playDos;
	UIButton * playAmiga;
	UIButton * playMixed;
	UIButton * chooseFolder;
	UIButton * chooseFiles;
}

+ (void)show {
	for (UIScene * scene in UIApplication.sharedApplication.connectedScenes) {
		if ([scene isKindOfClass:UIWindowScene.class] &&
			[scene.session.role
				isEqualToString:UIWindowSceneSessionRoleApplication]) {
			setup__window =
				[[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
			break;
		}
	}

	if (setup__window == nil) {
		setup__window =
			[[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
	}

	setup__window.rootViewController = [SetupViewController new];
	[setup__window makeKeyAndVisible];
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
	return UIInterfaceOrientationMaskLandscape;
}

- (void)viewDidLoad {
	[super viewDidLoad];
	self.view.backgroundColor = UIColor.systemBackgroundColor;

	UILabel * title = [self label:@"FreeRod" style:UIFontTextStyleLargeTitle];

	playDos = [self button:@"Play the DOS version" action:@selector(playDos)];
	playAmiga = [self button:@"Play the Amiga version"
					  action:@selector(playAmiga)];
	playMixed = [self button:@"Play mixed mode" action:@selector(playMixed)];
	status = [self label:@"FreeRod needs the files of your own copy of Street "
						 @"Rod. Choose the folder or ZIP file they are in, or "
						 @"the files themselves. They are copied into the app."
				   style:UIFontTextStyleBody];
	chooseFolder = [self button:@"Choose folder"
						 action:@selector(chooseFolder)];
	chooseFiles = [self button:@"Choose ZIP or game files"
						action:@selector(chooseFiles)];

	UILabel * needed =
		[self label:@"DOS: Sr.exe, Lib1, Lib2 and Hot_data\n"
					@"Amiga: the files of both disks (Street_Rod, libstart.p, "
					@"srl0.wave, srl1.wave, srl.ins, srl.env, msr.note, lib.p, "
					@"SR_data)"
			  style:UIFontTextStyleFootnote];
	UIStackView * column = [[UIStackView alloc] initWithArrangedSubviews:@[
		title,
		playDos,
		playAmiga,
		playMixed,
		status,
		chooseFolder,
		chooseFiles,
		needed,
	]];

	column.axis = UILayoutConstraintAxisVertical;
	column.spacing = 12;
	column.translatesAutoresizingMaskIntoConstraints = NO;

	UIScrollView * scroll = [UIScrollView new];

	scroll.translatesAutoresizingMaskIntoConstraints = NO;
	[scroll addSubview:column];
	[self.view addSubview:scroll];

	UILayoutGuide * safe = self.view.safeAreaLayoutGuide;
	UILayoutGuide * content = scroll.contentLayoutGuide;

	[NSLayoutConstraint activateConstraints:@[
		[scroll.topAnchor constraintEqualToAnchor:safe.topAnchor],
		[scroll.bottomAnchor constraintEqualToAnchor:self.view.bottomAnchor],
		[scroll.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
		[scroll.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
		[column.topAnchor constraintEqualToAnchor:content.topAnchor
										 constant:16],
		[column.bottomAnchor constraintEqualToAnchor:content.bottomAnchor
											constant:-32],
		[column.leadingAnchor constraintEqualToAnchor:content.leadingAnchor
											 constant:16],
		[column.trailingAnchor constraintEqualToAnchor:content.trailingAnchor
											  constant:-16],
		[column.widthAnchor
			constraintEqualToAnchor:scroll.frameLayoutGuide.widthAnchor
						   constant:-32],
	]];

	[self showState];
}

- (UILabel *)label:(NSString *)text style:(UIFontTextStyle)style {
	UILabel * label = [UILabel new];

	label.text = text;
	label.font = [UIFont preferredFontForTextStyle:style];
	label.numberOfLines = 0;

	return label;
}

- (UIButton *)button:(NSString *)title action:(SEL)action {
	UIButton * button = [UIButton
		buttonWithConfiguration:[UIButtonConfiguration grayButtonConfiguration]
				  primaryAction:nil];

	[button setTitle:title forState:UIControlStateNormal];
	[button addTarget:self
				  action:action
		forControlEvents:UIControlEventTouchUpInside];

	return button;
}

/** Offer the versions whose files are there. */
- (void)showState {
	char names[SETUP_NAMES];
	bool hasDos = files_missing(FILES_DOS, names, sizeof names) == 0;
	bool hasAmiga = files_missing(FILES_AMIGA, names, sizeof names) == 0;

	playDos.hidden = !hasDos;
	playAmiga.hidden = !hasAmiga;
	playMixed.hidden = !hasDos || !hasAmiga;
}

- (void)playDos {
	[self playWith:nil];
}

- (void)playAmiga {
	[self playWith:@"--amiga"];
}

- (void)playMixed {
	[self playWith:@"--amiga-looks"];
}

/**
 * Start the game from the run loop. It does not return before the player quits,
 * and a button's action must: iOS shows nothing new and sends no more touches
 * until then.
 */
- (void)playWith:(NSString *)option {
	[self setChoosing:NO];
	[self performSelector:@selector(run:) withObject:option afterDelay:0];
}

/**
 * Run the game until it ends. The files and saved games are where it looks for
 * them without options (main.m).
 */
- (void)run:(NSString *)option {
	char   program[] = "freerod";
	char * arguments[] = { program, (char *)option.UTF8String, NULL };

	setup__window.hidden = YES;
	SDL_SetiOSEventPump(true);

	int result = SDL_main(option != nil ? 2 : 1, arguments);

	SDL_SetiOSEventPump(false);

	if (result != SETUP_NOT_STARTED) {
		/* The game's data is not reset when it starts again. */
		exit(0);
	}

	status.text = @"The game did not start with these files. Choose the files "
				  @"of another copy.";
	[self setChoosing:YES];
	[setup__window makeKeyAndVisible];
}

- (void)chooseFolder {
	UIDocumentPickerViewController * picker =
		[[UIDocumentPickerViewController alloc]
			initForOpeningContentTypes:@[ UTTypeFolder ]];

	[self pick:picker];
}

- (void)chooseFiles {
	UIDocumentPickerViewController * picker =
		[[UIDocumentPickerViewController alloc]
			initForOpeningContentTypes:@[ UTTypeData ]
								asCopy:YES];

	picker.allowsMultipleSelection = YES;
	[self pick:picker];
}

- (void)pick:(UIDocumentPickerViewController *)picker {
	picker.delegate = self;
	[self presentViewController:picker animated:YES completion:nil];
}

- (void)documentPicker:(UIDocumentPickerViewController *)controller
	didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
	status.text = @"Copying the game files…";
	[self setChoosing:NO];

	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		files_Found found = { { false } };
		NSString *	failed = nil;

		for (NSURL * url in urls) {
			BOOL scoped = [url startAccessingSecurityScopedResource];

			failed = [self import:url found:&found] ?: failed;

			if (scoped) {
				[url stopAccessingSecurityScopedResource];
			}
		}

		NSString * text = [self describe:found failed:failed];

		dispatch_async(dispatch_get_main_queue(), ^{
			self->status.text = text;
			[self setChoosing:YES];
			[self showState];
		});
	});
}

- (void)setChoosing:(BOOL)enabled {
	chooseFolder.enabled = enabled;
	chooseFiles.enabled = enabled;
	playDos.enabled = enabled;
	playAmiga.enabled = enabled;
	playMixed.enabled = enabled;
}

- (NSString *)describe:(files_Found)found failed:(NSString *)failed {
	if (failed != nil) {
		return [NSString
			stringWithFormat:@"This file could not be read: %@", failed];
	}

	bool any = false;

	for (int version = 0; version < FILES_VERSIONS; version++) {
		char names[SETUP_NAMES];

		if (!found.versions[version]) {
			continue;
		}

		any = true;

		if (files_missing((files_Version)version, names, sizeof names) > 0) {
			return [NSString stringWithFormat:@"Still missing: %s", names];
		}
	}

	return any ? @"Ready to play." : @"No Street Rod files were found there.";
}

/** Import what the player chose. Returns the name of a file that failed. */
- (NSString *)import:(NSURL *)url found:(files_Found *)pFound {
	NSNumber * isFolder = nil;

	[url getResourceValue:&isFolder forKey:NSURLIsDirectoryKey error:nil];

	if (!isFolder.boolValue) {
		return [self importFile:url found:pFound];
	}

	NSDirectoryEnumerator<NSURL *> * files = [NSFileManager.defaultManager
				   enumeratorAtURL:url
		includingPropertiesForKeys:@[ NSURLIsRegularFileKey ]
						   options:NSDirectoryEnumerationSkipsPackageDescendants
					  errorHandler:nil];

	if (files == nil) {
		return url.lastPathComponent;
	}

	NSString * failed = nil;

	for (NSURL * file in files) {
		NSNumber * isFile = nil;

		if (files.level > setup__maxDepth) {
			[files skipDescendants];
		}

		[file getResourceValue:&isFile forKey:NSURLIsRegularFileKey error:nil];

		if (isFile.boolValue &&
			files_isGameFile(file.lastPathComponent.UTF8String)) {
			failed = [self importFile:file found:pFound] ?: failed;
		}
	}

	return failed;
}

/**
 * Import a game file or a ZIP file. Returns its name if that failed.
 */
- (NSString *)importFile:(NSURL *)url found:(files_Found *)pFound {
	const char *	   pName = url.lastPathComponent.UTF8String;
	bool			   isGameFile = files_isGameFile(pName);
	unsigned long long limit = isGameFile ? FILES_MAX_SIZE : setup__maxZipSize;
	__block bool	   imported = false;

	/* Coordinated, so that a file in iCloud Drive is downloaded first. */
	[[[NSFileCoordinator alloc] initWithFilePresenter:nil]
		coordinateReadingItemAtURL:url
						   options:NSFileCoordinatorReadingWithoutChanges
							 error:nil
						byAccessor:^(NSURL * place) {
							NSNumber * size = nil;

							[place getResourceValue:&size
											 forKey:NSURLFileSizeKey
											  error:nil];

							if (size.unsignedLongLongValue > limit) {
								return;
							}

							NSData * data = [NSData
								dataWithContentsOfURL:place
											  options:NSDataReadingMappedIfSafe
												error:nil];

							if (data == nil) {
								return;
							}

							imported = isGameFile
								? files_store(
									  pName,
									  data.bytes,
									  data.length,
									  pFound
								  )
								: files_importZip(
									  data.bytes,
									  data.length,
									  pFound
								  );
						}];

	return imported ? nil : url.lastPathComponent;
}

@end
