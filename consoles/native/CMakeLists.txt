# The game for a console that we talk to ourselves; build.py picks the toolchain file.
cmake_minimum_required(VERSION 3.13)
project(beyond-the-fissure C CXX)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# ROOT: our engine, as build.py took it from the repository
add_executable(game main.cpp ${CONSOLE}.cpp ${DATA_CPP}
  ${ROOT}/src/engine/video.cpp ${ROOT}/src/engine/resource.cpp ${ROOT}/src/engine/vm.cpp ${ROOT}/src/engine/sound.cpp
  ${ROOT}/src/engine/game_data_rom.cpp ${ROOT}/src/hal/display.cpp ${ROOT}/src/hal/storage.cpp)
set_target_properties(game PROPERTIES CXX_STANDARD 17 OUTPUT_NAME game SUFFIX .elf)
target_include_directories(game PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${ROOT}/include ${ROOT}/src ${GENERATED})
target_compile_definitions(game PRIVATE BTF_EMBED_DATA)
target_compile_options(game PRIVATE -ffile-prefix-map=${GENERATED}=. -ffile-prefix-map=/src=. -Wall)
if(REPLAY)
  target_compile_definitions(game PRIVATE BTF_REPLAY)
endif()
if(CONSOLE STREQUAL "3ds")
  ctr_generate_smdh(OUTPUT game.smdh NAME "Beyond the Fissure" DESCRIPTION "A cinematic adventure" AUTHOR "Tony Mamacos" VERSION ${VERSION} ICON ${GENERATED}/icon.png)
  ctr_create_3dsx(game SMDH game.smdh)
endif()
