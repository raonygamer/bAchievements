cmake_minimum_required(VERSION 3.25)
project(bAchievements VERSION 0.1.0 LANGUAGES C CXX)

if(NOT TARGET bFoundry::SDK)
    set(BRUNNER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../bRunner" CACHE PATH "bRunner checkout with bFoundry")
    set(RUNNER_MODS_DIR "${CMAKE_BINARY_DIR}/mods" CACHE PATH "Build packages here")
    add_subdirectory("${BRUNNER_SOURCE_DIR}" bRunner EXCLUDE_FROM_ALL)
    include("${BRUNNER_SOURCE_DIR}/packages/bFoundry/cmake/FoundryMod.cmake")
endif()

add_library(AchievementProgress STATIC
    src/progress/Archive.cpp
    src/progress/Ledger.cpp)
target_include_directories(AchievementProgress PUBLIC include)
target_compile_features(AchievementProgress PUBLIC cxx_std_23)
target_link_libraries(AchievementProgress PUBLIC bFoundry::SDK)
set_target_properties(AchievementProgress PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(AchievementProgress PRIVATE -Wall -Wextra -Wpedantic -Werror=shadow)
endif()

brunner_test_option(ACHIEVEMENTS_BUILD_TESTS "Build bAchievements tests")
if(ACHIEVEMENTS_BUILD_TESTS)
    enable_testing()
    brunner_add_test(achievements-ledger tests/LedgerTest.cpp LIBRARIES AchievementProgress)
    brunner_add_test(achievements-archive tests/ArchiveTest.cpp LIBRARIES AchievementProgress)
endif()
