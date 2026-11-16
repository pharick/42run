# engine: portable rendering + math. OpenGL 4.1 core through the loader in gl/, no OS calls.
add_library(engine STATIC
    bmp.cpp
    camera.cpp
    file_watch.cpp
    fixed_step.cpp
    font.cpp
    frame_timer.cpp
    gl/gl.cpp
    image.cpp
    io.cpp
    mesh_data.cpp
    mesh.cpp
    obj.cpp
    passes/object_pass.cpp
    passes/post_pass.cpp
    passes/sky_pass.cpp
    passes/ui_pass.cpp
    primitives.cpp
    render_target.cpp
    renderer.cpp
    shader.cpp
    texture.cpp
)

target_include_directories(engine PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(engine
    PUBLIC  khronos_headers
    PRIVATE project_warnings)
