# game: the runner. Pure logic + draw submission; sees engine/ headers only.
add_library(game STATIC
    game.cpp
    inspector.cpp
    play/collectibles.cpp
    play/obstacles.cpp
    play/pattern.cpp
    play/player.cpp
    play/stumble.cpp
    rig/kitten.cpp
    rig/leg.cpp
    rig/runner.cpp
    story/narrator.cpp
    story/story.cpp
    tuning.cpp
    view/game_view.cpp
    view/mesh_registry.cpp
    view/screens.cpp
    world/aabb.cpp
    world/chunk.cpp
    world/generator.cpp
    world/kit.cpp
    world/lane_occupancy.cpp
    world/sky.cpp
    world/track.cpp
)

target_include_directories(game PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(game
    PUBLIC  engine
    PRIVATE project_warnings)
