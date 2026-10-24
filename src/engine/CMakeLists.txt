# engine: portable rendering + math. OpenGL 4.1 core through the loader in gl/, no OS calls.
# Add sources here as the milestones land (M1.1 gl/gl.cpp, M1.3 shader.cpp, ...).
add_library(engine STATIC
    camera/camera.cpp
    frame_timer/frame_timer.cpp
    gl/gl.cpp
    io/io.cpp
    mesh/mesh.cpp
    mesh/obj.cpp
    renderer/renderer.cpp
    shader/shader.cpp
    texture/bmp.cpp
    texture/texture.cpp
)

target_include_directories(engine PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(engine
    PUBLIC  khronos_headers
    PRIVATE project_warnings)
