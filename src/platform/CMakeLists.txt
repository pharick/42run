# platform: window + GL 4.1 context + input + time + file access, one backend per build.
# Sources come from cmake/backend.cmake; nothing OS-specific leaks past platform.hpp.
add_library(platform STATIC ${RUN_BACKEND_SOURCES})

target_include_directories(platform PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(platform
    PUBLIC  khronos_headers        # glcorearb.h typedefs for glGetProcAddress's return types
    PRIVATE ${RUN_BACKEND_LIBS} project_warnings)
target_compile_definitions(platform PRIVATE ${RUN_BACKEND_DEFS})

# Objective-C++ (the Cocoa backend only): ARC manages the NSWindow/NSView/NSOpenGLContext
# lifetimes, and every NSOpenGL* class is deprecated since 10.14, which -Werror would
# otherwise turn into a hard error. Evaluates to nothing on other OSes.
target_compile_options(platform PRIVATE
    "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc;-Wno-deprecated-declarations>")
