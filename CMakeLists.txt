cmake_minimum_required(VERSION 3.21)
# src/version.h is the only place with the version number.
file(STRINGS src/version.h FREEROD_VERSION REGEX "define FREEROD_VERSION")
string(REGEX REPLACE ".*\"([0-9.]+)\".*" "\\1" FREEROD_VERSION "${FREEROD_VERSION}")
project(FreeRod VERSION ${FREEROD_VERSION} LANGUAGES C)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/version.h)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# compile_commands.json in the build directory, used by lint.bat.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The portable part (main.c, dos/, game/) as the library freerod_core.
add_subdirectory(src)

if(IOS)
    # The iPhone and iPad app: the same platform layer in an app bundle.
    add_subdirectory(ios)
    return()
endif()

# The PC and Android builds: freerod_core with the SDL platform layer.
find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)

set(FREEROD_PLATFORM_SOURCES
    src/platform/platform.c
    src/platform/sound.c
    src/platform/touch.c
)

if(ANDROID)
    # The app loads libmain.so and calls its SDL_main (see android/).
    add_library(freerod SHARED ${FREEROD_PLATFORM_SOURCES})
    set_target_properties(freerod PROPERTIES OUTPUT_NAME main)
    set_source_files_properties(src/main.c
        TARGET_DIRECTORY freerod_core
        PROPERTIES COMPILE_DEFINITIONS main=SDL_main
    )
    # Nothing in the library refers to it, so take it from freerod_core.
    target_link_options(freerod PRIVATE -Wl,-u,SDL_main)
else()
    add_executable(freerod ${FREEROD_PLATFORM_SOURCES})
endif()

if(WIN32)
    enable_language(RC)
    configure_file(src/platform/freerod.rc.in freerod.rc @ONLY)
    target_sources(freerod PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/freerod.rc")
endif()

# No SDL_main: platform.c defines SDL_MAIN_HANDLED and calls SDL_SetMainReady.
target_link_libraries(freerod PRIVATE
    freerod_core
    SDL3::SDL3
    SDL3_image::SDL3_image
)

if(MSVC)
    target_compile_options(freerod PRIVATE /W4 /utf-8)
    target_compile_definitions(freerod PRIVATE _CRT_SECURE_NO_WARNINGS)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(freerod PRIVATE -Wall -Wextra -Wpedantic)
endif()
