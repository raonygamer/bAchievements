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

foundry_mods_dir(mods)
set(package "${mods}/bachievements")
add_library(bAchievements SHARED
    src/Mod.cpp
    src/Session.cpp
    src/ui/AchievementScene.cpp
    src/ui/Insignia.cpp
    src/ui/NotificationQueue.cpp)
target_link_libraries(bAchievements PRIVATE AchievementProgress)
set_target_properties(bAchievements PROPERTIES SKIP_BUILD_RPATH ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(bAchievements PRIVATE -Wall -Wextra -Wpedantic -Werror=shadow -Wno-missing-field-initializers)
    target_link_options(bAchievements PRIVATE "LINKER:--no-undefined" "LINKER:--exclude-libs,ALL")
endif()
foundry_add_mod(bAchievements ID bachievements LIBRARY bAchievements UUID 7cfa7157-b735-4960-b39d-fc12a95db4ff
    NAME "bAchievements" AUTHOR rydev DESCRIPTION "Adds twenty campaign and combat achievements to each operator profile."
    MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/mod.json.in" PACKAGE_DIR "${package}")
configure_file(LICENSE "${package}/LICENSE" COPYONLY)
configure_file(assets/translations/menu.json "${package}/assets/translations/menu.json" COPYONLY)
set_property(TARGET bAchievements APPEND PROPERTY LINK_DEPENDS "${package}/mod.json" "${package}/LICENSE" "${package}/assets/translations/menu.json")
set(archive "${CMAKE_BINARY_DIR}/bachievements@${PROJECT_VERSION}.bmod")
add_custom_command(TARGET bAchievements POST_BUILD
    BYPRODUCTS "${archive}"
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${archive}"
        --format=zip mod.json lib LICENSE assets
    WORKING_DIRECTORY "${package}" VERBATIM)

brunner_test_option(ACHIEVEMENTS_BUILD_TESTS "Build bAchievements tests")
if(ACHIEVEMENTS_BUILD_TESTS)
    enable_testing()
    brunner_add_test(achievements-ledger tests/LedgerTest.cpp LIBRARIES AchievementProgress)
    brunner_add_test(achievements-archive tests/ArchiveTest.cpp LIBRARIES AchievementProgress)
    brunner_add_test(achievements-package tests/PackageTest.cpp LIBRARIES AchievementProgress ARGUMENT "${archive}")
    add_dependencies(tests-achievements-package bAchievements)
endif()
