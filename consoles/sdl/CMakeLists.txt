# The game for one of the SDL2 consoles; build.py picks the toolchain file. BUILD holds generated sources.
cmake_minimum_required(VERSION 3.13)
project(beyond-the-fissure C CXX)
# ROOT: our engine, as build.py took it from the repository
set(CMAKE_CXX_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_executable(game main_console.cpp ${DATA_CPP}
  ${ROOT}/src/engine/video.cpp ${ROOT}/src/engine/resource.cpp ${ROOT}/src/engine/vm.cpp ${ROOT}/src/engine/sound.cpp
  ${ROOT}/src/engine/game_data_rom.cpp ${ROOT}/src/hal/display.cpp ${ROOT}/src/hal/storage.cpp)
target_include_directories(game PRIVATE ${ROOT}/include ${ROOT}/src ${GENERATED})
target_compile_definitions(game PRIVATE BTF_EMBED_DATA)
target_compile_options(game PRIVATE -ffile-prefix-map=${GENERATED}=. -ffile-prefix-map=/src=. -Wall)
if(REPLAY)
  target_compile_definitions(game PRIVATE BTF_REPLAY)
endif()
find_package(PkgConfig REQUIRED)
pkg_search_module(SDL2 REQUIRED sdl2)
target_include_directories(game PRIVATE ${SDL2_INCLUDE_DIRS})
target_compile_options(game PRIVATE ${SDL2_CFLAGS_OTHER})
target_link_libraries(game PRIVATE ${SDL2_STATIC_LDFLAGS} ${SDL2_STATIC_LIBRARIES})

if(CONSOLE STREQUAL "psp")
  target_link_libraries(game PRIVATE pspge psppower)
  create_pbp_file(TARGET game TITLE "Beyond the Fissure" ICON_PATH NULL BACKGROUND_PATH NULL PREVIEW_PATH NULL VERSION ${PSP_VERSION} BUILD_PRX)
elseif(CONSOLE STREQUAL "vita")
  include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
  vita_create_self(eboot.bin game UNSAFE)
  vita_create_vpk(game.vpk BTFI00001 eboot.bin VERSION ${VITA_VERSION} NAME "Beyond the Fissure")
elseif(CONSOLE STREQUAL "switch")
  nx_generate_nacp(OUTPUT game.nacp NAME "Beyond the Fissure" AUTHOR "Tony Mamacos" VERSION ${VERSION})
  nx_create_nro(game NACP game.nacp)
elseif(CONSOLE STREQUAL "wii" OR CONSOLE STREQUAL "gamecube")
  ogc_create_dol(game)
elseif(CONSOLE STREQUAL "wiiu")
  wut_create_rpx(game)
  wut_create_wuhb(game NAME "Beyond the Fissure" SHORTNAME "Beyond the Fissure" AUTHOR "Tony Mamacos")
elseif(CONSOLE STREQUAL "xbox")
  set(TOOLS $ENV{NXDK_DIR}/tools)
  add_custom_command(TARGET game POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory disc
    COMMAND ${TOOLS}/cxbe/cxbe -OUT:disc/default.xbe "-TITLE:Beyond the Fissure" $<TARGET_FILE:game>
    # the times these two write, to a fixed one: the program's, its certificate's, the disc's
    COMMAND sh -c "for at in 276 380; do printf '\\0\\0\\0\\140' | dd of=disc/default.xbe bs=1 seek=$at conv=notrunc status=none; done" VERBATIM
    COMMAND ${CMAKE_COMMAND} -E remove -f game.iso
    COMMAND ${TOOLS}/extract-xiso/build/extract-xiso -c disc game.iso
    COMMAND sh -c "printf '\\0\\0\\0\\0\\0\\0\\332\\1' | dd of=game.iso bs=1 seek=65564 conv=notrunc status=none" VERBATIM)
endif()
