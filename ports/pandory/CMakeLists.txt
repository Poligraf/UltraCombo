# UltraCombo for the Pandory DX. See README.md; build.sh runs this.
cmake_minimum_required(VERSION 3.10)
project(ultracombo_pandory C)
set(CMAKE_SKIP_RPATH TRUE)   # after project(), which drops it on a first configure
get_filename_component(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
set(UC_SDL2_INCLUDE "" CACHE PATH "SDL 2.0.7 include folder (contains SDL.h)")
set(PDX_LIBS ${UC_PANDORY_SDK}/libraries_from_pandoradx)
if(NOT EXISTS ${UC_SDL2_INCLUDE}/SDL.h)
  message(FATAL_ERROR "UC_SDL2_INCLUDE has no SDL.h: git clone --depth 1 --branch release-2.0.7 https://github.com/libsdl-org/SDL and give its include folder")
endif()
if(NOT EXISTS ${PDX_LIBS}/libSDL2-2.0.so.0)
  message(FATAL_ERROR "UC_PANDORY_SDK must be the pandorydx-toolchain checkout (no ${PDX_LIBS}/libSDL2-2.0.so.0)")
endif()
include(${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake)
set(G ${CMAKE_CURRENT_BINARY_DIR}/gen)
file(MAKE_DIRECTORY ${G}/SDL2)
file(GLOB _h ${UC_SDL2_INCLUDE}/*.h)
file(COPY ${_h} DESTINATION ${G}/SDL2)      # the program says #include <SDL2/SDL.h>
set(UC_VERSION "1.2.8-pandory" CACHE STRING "shown in the log")
file(WRITE ${G}/version.c "const char uc_version[] = \"${UC_VERSION}\";\n")
add_custom_command(OUTPUT ${G}/rec_headers.c
  COMMAND python3 ${ROOT}/tools/embed.py ${G}/rec_headers.c rec_abi_h=${ROOT}/src/rec_abi.h rec_gen_h=${ROOT}/src/rec_gen.h adsp_core_h=${ROOT}/src/adsp_core.h
  DEPENDS ${ROOT}/src/rec_abi.h ${ROOT}/src/rec_gen.h ${ROOT}/src/adsp_core.h ${ROOT}/tools/embed.py)
set(SRCS)
foreach(f ${UC_SOURCES})
  list(APPEND SRCS ${ROOT}/src/${f}.c)
endforeach()
set(CHDR ${ROOT}/src/third_party/libchdr)
add_executable(ultracombo ${SRCS} ${G}/version.c ${G}/rec_headers.c pandory_frontend.c pandory_crash.c ${ROOT}/src/third_party/libchdr_all.c)
target_include_directories(ultracombo PRIVATE ${G} ${G}/SDL2 ${ROOT}/src ${CMAKE_CURRENT_SOURCE_DIR} ${CHDR}/include
  ${CHDR}/deps/lzma-26.02/include ${CHDR}/deps/miniz-3.1.2 ${CHDR}/deps/zstd-1.5.7)
target_compile_definitions(ultracombo PRIVATE PANDORY=1)
target_compile_options(ultracombo PRIVATE -std=gnu11 -fsigned-char -ffp-contract=off)
target_link_libraries(ultracombo PRIVATE ${PDX_LIBS}/libSDL2-2.0.so.0 m pthread dl -Wl,-rpath-link,${PDX_LIBS} -Wl,--allow-shlib-undefined)
