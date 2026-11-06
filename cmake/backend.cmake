# Picks exactly one platform backend per build and exposes it as:
#   RUN_BACKEND          cocoa | win32 | x11 | stub
#   RUN_BACKEND_SOURCES  source files (relative to src/platform/)
#   RUN_BACKEND_LIBS     system libraries / frameworks to link
#   RUN_BACKEND_DEFS     compile definitions for the platform library only
#
# game/ and engine/ never see any of this; they only link `platform`. The stub is a backend of
# its own (RUN_PLATFORM=stub): init() fails and everything else is inert, for builds without a
# windowing system.

set(RUN_BACKEND ${RUN_PLATFORM})
if(RUN_BACKEND STREQUAL "auto")
    if(APPLE)
        set(RUN_BACKEND cocoa)
    elseif(WIN32)
        set(RUN_BACKEND win32)
    else()
        set(RUN_BACKEND x11)
    endif()
endif()

set(RUN_BACKEND_SOURCES "")
set(RUN_BACKEND_LIBS "")
set(RUN_BACKEND_DEFS "")

if(RUN_BACKEND STREQUAL "cocoa")
    if(NOT APPLE)
        message(FATAL_ERROR "RUN_PLATFORM=cocoa needs macOS")
    endif()
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    find_library(COCOA_FRAMEWORK Cocoa REQUIRED)
    find_library(OPENGL_FRAMEWORK OpenGL REQUIRED)
    list(APPEND RUN_BACKEND_SOURCES cocoa/platform_cocoa.mm)
    list(APPEND RUN_BACKEND_LIBS ${COCOA_FRAMEWORK} ${OPENGL_FRAMEWORK})
    list(APPEND RUN_BACKEND_DEFS GL_SILENCE_DEPRECATION)

elseif(RUN_BACKEND STREQUAL "win32")
    if(NOT WIN32)
        message(FATAL_ERROR "RUN_PLATFORM=win32 needs Windows")
    endif()
    list(APPEND RUN_BACKEND_SOURCES win32/platform_win32.cpp)
    list(APPEND RUN_BACKEND_LIBS opengl32 gdi32 user32 shcore)
    list(APPEND RUN_BACKEND_DEFS UNICODE _UNICODE)   # NOMINMAX etc. come from khronos_headers

elseif(RUN_BACKEND STREQUAL "x11")
    find_package(X11 REQUIRED)
    set(OpenGL_GL_PREFERENCE GLVND)   # libOpenGL + libGLX (the modern split); silences CMP0072
    find_package(OpenGL REQUIRED)
    list(APPEND RUN_BACKEND_SOURCES x11/platform_x11.cpp)
    list(APPEND RUN_BACKEND_LIBS X11::X11 OpenGL::GL OpenGL::GLX)

elseif(RUN_BACKEND STREQUAL "stub")
    list(APPEND RUN_BACKEND_SOURCES stub/platform_stub.cpp)

else()
    message(FATAL_ERROR "Unknown RUN_PLATFORM '${RUN_PLATFORM}' (auto, cocoa, win32, x11, stub)")
endif()

# Filesystem helpers (M0.7): exe-relative asset root, shared by every backend of an OS family.
if(WIN32)
    list(APPEND RUN_BACKEND_SOURCES fs/fs_win.cpp)
else()
    list(APPEND RUN_BACKEND_SOURCES fs/fs_posix.cpp)
endif()
