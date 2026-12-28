# The iPhone and iPad app. The top CMakeLists.txt adds this folder instead of
# the PC build when CMake configures for iOS (preset "ios").

cmake_minimum_required(VERSION 3.28) # xcframeworks
enable_language(OBJC)

set(FREEROD_BUNDLE_ID "io.github.arisuomi.freerod" CACHE STRING
    "The app's identifier. Apple accepts each one from one developer only.")
set(FREEROD_TEAM "" CACHE STRING
    "Apple developer team that signs the app; empty to choose it in Xcode")

# Downloads an official SDL package for Apple systems, a disk image, checks it
# and makes the library in it available as NAME::NAME.
function(freerod_fetch_sdl name url sha256)
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/sdl")
    set(framework "${folder}/${name}.xcframework")

    if(NOT EXISTS "${framework}")
        file(DOWNLOAD "${url}" "${folder}/${name}.dmg"
            EXPECTED_HASH SHA256=${sha256})
        execute_process(
            COMMAND hdiutil attach -quiet -nobrowse -readonly
                -mountpoint "${folder}/disk" "${folder}/${name}.dmg"
            COMMAND_ERROR_IS_FATAL ANY
        )
        execute_process(
            COMMAND cp -R "${folder}/disk/${name}.xcframework" "${folder}/"
            RESULT_VARIABLE result
        )
        execute_process(COMMAND hdiutil detach -quiet "${folder}/disk")

        if(NOT result EQUAL 0)
            file(REMOVE_RECURSE "${framework}")
            message(FATAL_ERROR "${name}.xcframework could not be copied")
        endif()
    endif()

    add_library(${name}::${name} SHARED IMPORTED)
    set_target_properties(${name}::${name} PROPERTIES
        IMPORTED_LOCATION "${framework}"
    )
    set(${name}_FRAMEWORK "${framework}" PARENT_SCOPE)
endfunction()

# The same releases as in the Android app.
freerod_fetch_sdl(SDL3
    https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.dmg
    9f5e89a9280b25ed82fc74f647d56fc75e5aac10da3e79851db43c9725365231
)
freerod_fetch_sdl(SDL3_image
    https://github.com/libsdl-org/SDL_image/releases/download/release-3.4.10/SDL3_image-3.4.10.dmg
    7143c92f9ba8d350f039bc562b2bbcb0176d004723ed5d2099a1dc1888e417da
)

add_executable(freerod MACOSX_BUNDLE
    main.m
    SetupViewController.m
    files.c
    ../src/platform/platform.c
    ../src/platform/sound.c
    ../src/platform/touch.c
    Assets.xcassets
)

# main.m has the app's main() and calls the game's as SDL_main.
set_source_files_properties(../src/main.c
    TARGET_DIRECTORY freerod_core
    PROPERTIES COMPILE_DEFINITIONS main=SDL_main
)
set_source_files_properties(main.m SetupViewController.m
    PROPERTIES COMPILE_OPTIONS -fobjc-arc
)
set_source_files_properties(Assets.xcassets
    PROPERTIES MACOSX_PACKAGE_LOCATION Resources
)

target_link_libraries(freerod PRIVATE
    freerod_core
    SDL3::SDL3
    SDL3_image::SDL3_image
    z
    "-framework UIKit"
    "-framework UniformTypeIdentifiers"
)
target_compile_options(freerod PRIVATE -Wall -Wextra)

set_target_properties(freerod PROPERTIES
    OUTPUT_NAME FreeRod
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${FREEROD_BUNDLE_ID}"
    XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${FREEROD_TEAM}"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon
    XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/Frameworks"
    XCODE_EMBED_FRAMEWORKS "${SDL3_FRAMEWORK};${SDL3_image_FRAMEWORK}"
    XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY ON
    XCODE_GENERATE_SCHEME ON
)
