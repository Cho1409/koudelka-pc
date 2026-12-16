cmake_minimum_required(VERSION 3.20)
project(PSXTitle C CXX)
set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/psxrecomp" CACHE PATH "Shared engine")
# Recomp Achievements (RecompLauncher): static library linked into the game (src/achievements.c).
# Its RetroAchievements part (casual) is on too: see src/achievements.c.
set(RL_ACH_RETROACHIEVEMENTS ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/RecompAchievements/sdk rl_achievements EXCLUDE_FROM_ALL)
# Release version for the RetroAchievements User-Agent (KoudelkaPC/<version>).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" KOUDELKA_VERSION)
string(STRIP "${KOUDELKA_VERSION}" KOUDELKA_VERSION)
set_property(SOURCE src/achievements.c APPEND PROPERTY
    COMPILE_DEFINITIONS "KOUDELKA_VERSION=\"${KOUDELKA_VERSION}\"")
include("${PSXRECOMP_ROOT}/cmake/PsxTitle.cmake")
psxrecomp_add_title()
