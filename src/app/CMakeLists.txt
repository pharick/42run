# app: what only the 42run executable needs but a test can still exercise without a window
# (command-line options, the frame stats line, the best-distance file). Sees engine/ headers
# only; never platform or game.
add_library(app STATIC
    best_distance.cpp
    frame_reporter.cpp
    options.cpp
)

target_include_directories(app PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(app
    PUBLIC  engine
    PRIVATE project_warnings)
