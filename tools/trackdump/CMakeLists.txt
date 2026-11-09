# trackdump: replays the spawner without the game and prints the lane grid as text (tools/README.md).
# Links the game library only; no GL, no platform. Never linked into 42run.
add_executable(trackdump trackdump.cpp)
target_link_libraries(trackdump PRIVATE game engine project_warnings)

if(RUN_BUILD_TESTS)
    # Smoke: the shipped assets and tuning replay without error.
    add_test(NAME trackdump_smoke
             COMMAND trackdump --assets ${CMAKE_SOURCE_DIR}/assets
                     --tuning ${CMAKE_SOURCE_DIR}/assets/tuning.txt --meters 200)
endif()
