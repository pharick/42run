# engine: portable rendering + math. OpenGL 4.1 core through the loader in gl/, no OS calls.
add_library(engine STATIC
    data/bmp.cpp
    data/image.cpp
    data/mesh_data.cpp
    data/obj.cpp
    data/primitives.cpp
    gl/gl.cpp
    gpu/mesh.cpp
    gpu/render_target.cpp
    gpu/shader.cpp
    gpu/texture.cpp
    io/file_watch.cpp
    io/io.cpp
    render/camera.cpp
    render/font.cpp
    render/passes/object_pass.cpp
    render/passes/post_pass.cpp
    render/passes/sky_pass.cpp
    render/passes/ui_pass.cpp
    render/renderer.cpp
    time/fixed_step.cpp
    time/frame_timer.cpp
)

target_include_directories(engine PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(engine
    PUBLIC  khronos_headers
    PRIVATE project_warnings)
