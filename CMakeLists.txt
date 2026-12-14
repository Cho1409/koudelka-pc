cmake_minimum_required(VERSION 3.20)
project(PSXTitle C CXX)
set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/psxrecomp" CACHE PATH "Shared engine")
# Recomp Achievements (RecompLauncher): static library linked into the game (src/achievements.c).
add_subdirectory(third_party/RecompAchievements/sdk rl_achievements EXCLUDE_FROM_ALL)
include("${PSXRECOMP_ROOT}/cmake/PsxTitle.cmake")
psxrecomp_add_title()
