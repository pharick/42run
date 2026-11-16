# game: the runner. Pure logic + draw submission; sees engine/ headers only.
add_library(game STATIC
    aabb.cpp
    runner.cpp
    chunk.cpp
    collectibles.cpp
    kitten.cpp
    game.cpp
    game_view.cpp
    generator.cpp
    inspector.cpp
    kit.cpp
    lane_occupancy.cpp
    leg.cpp
    mesh_registry.cpp
    obstacles.cpp
    pattern.cpp
    player.cpp
    screens.cpp
    sky.cpp
    track.cpp
    tuning.cpp
)

target_include_directories(game PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(game
    PUBLIC  engine
    PRIVATE project_warnings)
