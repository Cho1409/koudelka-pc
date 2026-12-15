# kdtool: extração do disco e análise do executável (ferramenta de desenvolvimento).
# Build:  cmake -S tools/kdtool -B build/kdtool -G Ninja -DCMAKE_C_COMPILER=clang
cmake_minimum_required(VERSION 3.20)
project(kdtool C)

# Sem tipo de build o CMake compila sem otimização, e os pacotes HD ficam lentos.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

get_filename_component(KD_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

add_executable(kdtool main.c psxexe.c chd2cue.c
    $<IF:$<PLATFORM_ID:Windows>,disc.c,disc_posix.c>
    bg_extract.c bg_pack.c bg_io.c bg_png.c bg_view.c
    img_io.c fmv_png.c fmv_jpeg.c mdec_v2.c fmv.c fmv_pack.c)

if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(kdtool PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# Suporte a CHD (formato das imagens do usuário) via libchdr.
set(KD_LIBCHDR "${KD_REPO_ROOT}/third_party/libchdr")
if(EXISTS "${KD_LIBCHDR}/CMakeLists.txt")
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(INSTALL_STATIC_LIBS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${KD_LIBCHDR}" libchdr EXCLUDE_FROM_ALL)
    target_link_libraries(kdtool PRIVATE chdr-static)
    target_compile_definitions(kdtool PRIVATE KD_WITH_CHD=1)
    message(STATUS "kdtool: suporte a CHD ativado")
else()
    message(STATUS "kdtool: third_party/libchdr ausente; CHD desativado (use BIN/CUE)")
endif()
