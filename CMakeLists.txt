# A tool that talks to the board, the emulator of the board (tools/emulator), and the tests, which build the board's
# programs with avr-gcc and run them in simavr.
# The board's library is in library/, and the package in engine/toolkit/ holds it compiled (see README.md): the programs
# are linked with that compiled file, as a person's are.
#   cmake -B build -DAVR_GCC=<toolchain folder> -DSIMAVR=<simavr sources, built>
#     [-DAVRDUDE=<avrdude folder> -DOPTIBOOT=<optiboot_atmega328.hex of the Arduino AVR core>]
#     [-DEMULATOR=<the emulator's program, to try it in place of one built here>]
cmake_minimum_required(VERSION 3.20)
project(toolkit-for-arduino-board CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Werror)
set(BOARD ${CMAKE_CURRENT_SOURCE_DIR}/engine/toolkit/toolkit-for-arduino/board)

# the computer's end of the line is Simplicial's, and so is the protocol, which it writes beside the library in every
# build as simplicial_protocol.h
set(SIMPLICIAL "" CACHE PATH "a Simplicial checkout: the line to the board, and what a written program includes")
if(NOT SIMPLICIAL)
  message(FATAL_ERROR "give -DSIMPLICIAL=<a Simplicial checkout>: the line to the board is there")
endif()
add_subdirectory(${SIMPLICIAL}/engine/boards/line board_line)

add_executable(board-talk tools/board_talk.cpp)
target_link_libraries(board-talk paperboat::board_line)

enable_testing()
# board/ keeps a copy of the package's LICENSE, so that a kept sketch takes the terms with it: the same file
add_test(NAME board_licence
         COMMAND ${CMAKE_COMMAND} -E compare_files ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE ${BOARD}/LICENSE)

set(AVR_GCC "" CACHE PATH "avr-gcc's folder, with bin/ in it")
set(SIMAVR "" CACHE PATH "simavr's sources, after make")
set(AVRDUDE "" CACHE PATH "avrdude's folder, with bin/ and etc/: the upload test")
set(OPTIBOOT "" CACHE FILEPATH "the Uno's bootloader, for the upload test (GPL-2.0-or-later, not kept here)")
set(WRITTEN "" CACHE PATH "the programs Simplicial wrote from its pin blocks (PAPERBOAT_TEST_PROGRAMS)")
set(LIBRARY "" CACHE FILEPATH "libsimplicial_uno.a as a release gives it out; without it, built from library/")
set(EMULATOR "" CACHE FILEPATH "the emulator as the tools' archive has it; without it, built from tools/emulator/")
if(NOT AVR_GCC OR NOT SIMAVR)
  message(WARNING "without -DAVR_GCC and -DSIMAVR the board's programs are neither built nor tried")
  return()
endif()

file(GLOB board_sources CONFIGURE_DEPENDS ${BOARD}/* ${CMAKE_CURRENT_SOURCE_DIR}/tests/programs/*.h
     ${CMAKE_CURRENT_SOURCE_DIR}/examples/motor-speed/*)
set(library ${LIBRARY})
if(NOT library)
  set(library ${CMAKE_CURRENT_BINARY_DIR}/library/libsimplicial_uno.a)
  file(GLOB library_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/library/*)
  add_custom_command(
    OUTPUT ${library}
    COMMAND ${CMAKE_COMMAND} -E env AVR_GCC=${AVR_GCC} SIMPLICIAL=${SIMPLICIAL}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/library.sh ${CMAKE_CURRENT_BINARY_DIR}/library
    DEPENDS ${library_sources} ${BOARD}/simplicial.h ${BOARD}/../targets/uno-r3.toml tools/library.sh
            ${SIMPLICIAL}/engine/boards/include/paperboat/boards/board_protocol.h
    VERBATIM)
endif()
set(programs "")
# name, source, defines, -O level; MODEL after them: with a model behind the pins
function(board_program name source defs opt)
  set(model "")
  set(line "")
  if(ARGN STREQUAL "MODEL")
    set(model 1)
    set(line ${SIMPLICIAL}/engine/boards/program/simplicial_pins_line.cpp)
  endif()
  set(out ${CMAKE_CURRENT_BINARY_DIR}/programs/${name})
  get_filename_component(source "${source}" ABSOLUTE)
  add_custom_command(
    OUTPUT ${out}/program.elf
    COMMAND ${CMAKE_COMMAND} -E env AVR_GCC=${AVR_GCC} SIMPLICIAL=${SIMPLICIAL} LIBRARY=${library} OPT=${opt}
            "DEFS=${defs}" MODEL=${model} ${CMAKE_CURRENT_SOURCE_DIR}/tools/avr-build.sh
            ${out} ${source}
    DEPENDS ${source} ${board_sources} ${library} ${SIMPLICIAL}/engine/boards/include/paperboat/boards/board_protocol.h
            tools/avr-build.sh ${line}
    VERBATIM)
  set(programs ${programs} ${out}/program.elf PARENT_SCOPE)
endfunction()
foreach(p check_inputs check_pwm check_servo check_run check_flow blink_alone check_outside motor_speed)
  board_program(${p} tests/programs/${p}.cpp "" -Os)
endforeach()
board_program(check_run_stop tests/programs/check_run.cpp "-DSTOP_LATE=true" -Os)
board_program(check_line tests/programs/check_line.cpp "-DNSIGNALS=28 -DDT_MS=3" -Os)
board_program(check_model tests/programs/check_model.cpp "" -Os MODEL)
if(WRITTEN)
  foreach(p written_pins written_motor)
    # as the program is written: a block whose output nothing reads keeps its line
    board_program(${p} ${WRITTEN}/${p}.cpp "-I${SIMPLICIAL}/engine/codegen/program -Wno-unused-variable" -Os)
  endforeach()
endif()
add_custom_target(board_programs ALL DEPENDS ${programs})

file(GLOB simavr_lib ${SIMAVR}/simavr/obj-*/libsimavr.a)
add_executable(test_sim tests/test_sim.cpp tests/sim/sim_board.cpp)
target_include_directories(test_sim PRIVATE tests/sim)
target_include_directories(test_sim SYSTEM PRIVATE ${SIMAVR}/simavr/sim)
target_link_libraries(test_sim paperboat::board_line ${simavr_lib} elf)
add_dependencies(test_sim board_programs)
add_test(NAME sim COMMAND test_sim ${CMAKE_CURRENT_BINARY_DIR}/programs)
set(emulator ${EMULATOR})
if(NOT emulator)
  add_executable(avr-emulator tools/emulator/emulator.cpp)
  target_include_directories(avr-emulator SYSTEM PRIVATE ${SIMAVR}/simavr/sim)
  target_link_libraries(avr-emulator ${simavr_lib} elf)
  set(emulator $<TARGET_FILE:avr-emulator>)
endif()
add_executable(test_emulator tests/test_emulator.cpp)
target_link_libraries(test_emulator paperboat::board_line)
add_dependencies(test_emulator board_programs)
add_test(NAME emulator COMMAND test_emulator ${emulator} ${CMAKE_CURRENT_BINARY_DIR}/programs)
if(WRITTEN)
  add_test(NAME written COMMAND test_sim ${CMAKE_CURRENT_BINARY_DIR}/programs --written)
endif()
if(AVRDUDE AND OPTIBOOT)
  add_test(NAME upload COMMAND test_sim ${CMAKE_CURRENT_BINARY_DIR}/programs --upload ${AVRDUDE} ${OPTIBOOT})
endif()
