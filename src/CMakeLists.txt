# freerod_core: the portable part of FreeRod (main.c, dos/, game/).
# No SDL and no platform code: a build links it with a platform layer that
# implements platform/platform.h (the PC, Android and iOS builds: platform/platform.c,
# platform/sound.c and platform/touch.c, see ../CMakeLists.txt). Other projects,
# such as an STM32 build, can use it with add_subdirectory(FreeRod/src freerod).

add_library(freerod_core STATIC
    main.c
    dos/dos.c
    dos/fpu.c
    game/amiga.c
    game/amigads.c
    game/anim.c
    game/calendar.c
    game/cars.c
    game/cars_amiga.c
    game/challenge.c
    game/challenge_amiga.c
    game/cursor.c
    game/drive.c
    game/drive_amiga.c
    game/driving.c
    game/driving_amiga.c
    game/event.c
    game/exe.c
    game/fame_amiga.c
    game/game.c
    game/garage.c
    game/garage_amiga.c
    game/hood.c
    game/station.c
    game/station_amiga.c
    game/street.c
    game/street_amiga.c
    game/race.c
    game/race_amiga.c
    game/fame.c
    game/mover.c
    game/globals.c
    game/hotdata.c
    game/input.c
    game/input_amiga.c
    game/lib.c
    game/opening.c
    game/opening_amiga.c
    game/paper.c
    game/paper_amiga.c
    game/question.c
    game/question_amiga.c
    game/effects.c
    game/effects_amiga.c
    game/music.c
    game/music_amiga.c
    game/random.c
    game/random_amiga.c
    game/road.c
    game/road_amiga.c
    game/roaddraw.c
    game/roadpic.c
    game/roadstate.c
    game/roadcar.c
    game/roadview.c
    game/rules.c
    game/save.c
    game/save_amiga.c
    game/screen.c
    game/screen_amiga.c
    game/text.c
    game/ui.c
    game/video.c
    game/video_amiga.c
)

target_include_directories(freerod_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(freerod_core PUBLIC c_std_11)

if(MSVC)
    target_compile_options(freerod_core PRIVATE /W4 /utf-8)
    target_compile_definitions(freerod_core PRIVATE _CRT_SECURE_NO_WARNINGS)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(freerod_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
