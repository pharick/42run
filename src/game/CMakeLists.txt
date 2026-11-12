# game: the runner. Pure logic + draw submission; sees engine/ headers only.
add_library(game STATIC
    aabb.cpp
    character.cpp
    chunk.cpp
    collectibles.cpp
    companion.cpp
    game.cpp
    generator.cpp
    hud.cpp
    inspector.cpp
    kit.cpp
    lane_occupancy.cpp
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
