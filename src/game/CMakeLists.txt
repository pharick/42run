# game: the runner. Pure logic + draw submission; sees engine/ headers only.
# Add sources here as the milestones land (M2.1 game.cpp, M2.2 player.cpp, ...).
add_library(game STATIC
    chunk.cpp
    collision.cpp
    game.cpp
    generator.cpp
    hud.cpp
    kit.cpp
    player.cpp
    track.cpp
)

target_include_directories(game PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(game
    PUBLIC  engine
    PRIVATE project_warnings)
