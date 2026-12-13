cmake_minimum_required(VERSION 3.20)
project(Koudelka C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# ------------------------------------------------------------------
# kdtool: extração do disco e análise do executável
# ------------------------------------------------------------------
add_executable(kdtool
    tools/kdtool/main.c
    tools/kdtool/disc.c
    tools/kdtool/psxexe.c
)

if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(kdtool PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# Suporte a CHD (formato das imagens do usuário) via libchdr, se presente.
if(EXISTS "${CMAKE_SOURCE_DIR}/third_party/libchdr/CMakeLists.txt")
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(INSTALL_STATIC_LIBS OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/libchdr EXCLUDE_FROM_ALL)
    target_link_libraries(kdtool PRIVATE chdr-static)
    target_compile_definitions(kdtool PRIVATE KD_WITH_CHD=1)
    message(STATUS "kdtool: suporte a CHD ativado")
else()
    message(STATUS "kdtool: third_party/libchdr ausente; CHD desativado (use BIN/CUE)")
endif()
