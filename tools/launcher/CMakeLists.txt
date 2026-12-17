# Koudelka PC ??? launcher pr??prio (SDL3 + OpenGL3 + Dear ImGui).
# Usa o ImGui e o stb_image do subm??dulo recomp-ui s?? para leitura.
cmake_minimum_required(VERSION 3.20)
project(KoudelkaLauncher C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(KOUDELKA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "Raiz do reposit??rio")
set(UI "${KOUDELKA_ROOT}/recomp-ui/src/third_party")
file(READ "${KOUDELKA_ROOT}/VERSION" KL_VERSION)
string(STRIP "${KL_VERSION}" KL_VERSION)

find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3-static)

add_executable(KoudelkaLauncher WIN32
    src/main.cpp
    src/store.cpp
    src/install.cpp
    src/proc.cpp
    src/hdpacks.cpp
    src/hdtools.cpp
    src/lang.cpp
    src/discscan.cpp
    ${KOUDELKA_ROOT}/tools/kdtool/disc.c
    res/launcher.rc
    ${UI}/tinyfiledialogs.c
    ${UI}/imgui/imgui.cpp
    ${UI}/imgui/imgui_draw.cpp
    ${UI}/imgui/imgui_tables.cpp
    ${UI}/imgui/imgui_widgets.cpp
    ${UI}/imgui/backends/imgui_impl_sdl3.cpp
    ${UI}/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(KoudelkaLauncher PRIVATE ${UI}/imgui ${UI} ${KOUDELKA_ROOT}/tools/kdtool)
target_compile_definitions(KoudelkaLauncher PRIVATE KL_VERSION="${KL_VERSION}" UNICODE _UNICODE)
target_link_libraries(KoudelkaLauncher PRIVATE SDL3::SDL3-static opengl32 shell32 comdlg32 ole32 winhttp bcrypt)
if(MINGW)
    target_link_options(KoudelkaLauncher PRIVATE -static -static-libgcc -static-libstdc++)
endif()
# Leitura de CHD para identificar os discos pelo serial (pagina Discos).
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(INSTALL_STATIC_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory("${KOUDELKA_ROOT}/third_party/libchdr" libchdr EXCLUDE_FROM_ALL)
target_link_libraries(KoudelkaLauncher PRIVATE chdr-static)
target_compile_definitions(KoudelkaLauncher PRIVATE KD_WITH_CHD=1)
# RetroAchievements (casual): sign-in on the Saves page; the game itself plays the set.
set(RL_ACH_RETROACHIEVEMENTS ON CACHE BOOL "" FORCE)
add_subdirectory("${KOUDELKA_ROOT}/third_party/RecompAchievements/sdk" rl_achievements EXCLUDE_FROM_ALL)
target_link_libraries(KoudelkaLauncher PRIVATE rl_achievements)
set_target_properties(KoudelkaLauncher PROPERTIES OUTPUT_NAME "Koudelka Launcher")

# git.exe falso do pacote do jogador (ver src/nogit.c).
add_executable(nogit src/nogit.c)
set_target_properties(nogit PROPERTIES OUTPUT_NAME git)
if(MINGW)
    target_link_options(nogit PRIVATE -static)
endif()
