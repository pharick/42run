# Picks exactly one platform backend per build and exposes it as:
#   RUN_BACKEND          cocoa | win32 | x11 | wayland | stub
#   RUN_BACKEND_SOURCES  source files (relative to src/platform/)
#   RUN_BACKEND_LIBS     system libraries / frameworks to link
#   RUN_BACKEND_DEFS     compile definitions for the platform library only
#
# game/ and engine/ never see any of this; they only link `platform`.
# A backend whose source file is not written yet falls back to the stub, so the
# tree configures on every OS during M0.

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

set(_platform_dir ${CMAKE_SOURCE_DIR}/src/platform)

if(RUN_BACKEND STREQUAL "cocoa")
    if(NOT APPLE)
        message(FATAL_ERROR "RUN_PLATFORM=cocoa needs macOS")
    endif()
    set(_backend_src cocoa/platform_cocoa.mm)
    if(EXISTS ${_platform_dir}/${_backend_src})
        enable_language(OBJCXX)
        set(CMAKE_OBJCXX_STANDARD 20)
        set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
        find_library(COCOA_FRAMEWORK Cocoa REQUIRED)
        find_library(OPENGL_FRAMEWORK OpenGL REQUIRED)
        list(APPEND RUN_BACKEND_LIBS ${COCOA_FRAMEWORK} ${OPENGL_FRAMEWORK})
        list(APPEND RUN_BACKEND_DEFS GL_SILENCE_DEPRECATION)
    endif()

elseif(RUN_BACKEND STREQUAL "win32")
    if(NOT WIN32)
        message(FATAL_ERROR "RUN_PLATFORM=win32 needs Windows")
    endif()
    set(_backend_src win32/platform_win32.cpp)
    if(EXISTS ${_platform_dir}/${_backend_src})
        list(APPEND RUN_BACKEND_LIBS opengl32 gdi32 user32 shcore)
        list(APPEND RUN_BACKEND_DEFS UNICODE _UNICODE)   # NOMINMAX etc. come from khronos_headers
    endif()

elseif(RUN_BACKEND STREQUAL "x11")
    set(_backend_src x11/platform_x11.cpp)
    if(EXISTS ${_platform_dir}/${_backend_src})
        find_package(X11 REQUIRED)
        set(OpenGL_GL_PREFERENCE GLVND)   # libOpenGL + libGLX (the modern split); silences CMP0072
        find_package(OpenGL REQUIRED)
        list(APPEND RUN_BACKEND_LIBS X11::X11 OpenGL::GL OpenGL::GLX)
    endif()

elseif(RUN_BACKEND STREQUAL "wayland")
    set(_backend_src wayland/platform_wayland.cpp)
    if(EXISTS ${_platform_dir}/${_backend_src})
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET
                          wayland-client wayland-egl egl xkbcommon)
        list(APPEND RUN_BACKEND_LIBS PkgConfig::WAYLAND)
    endif()

elseif(RUN_BACKEND STREQUAL "stub")
    set(_backend_src stub/platform_stub.cpp)

else()
    message(FATAL_ERROR "Unknown RUN_PLATFORM '${RUN_PLATFORM}'")
endif()

if(NOT EXISTS ${_platform_dir}/${_backend_src})
    message(STATUS "backend '${RUN_BACKEND}' (${_backend_src}) is not written yet -> using stub")
    set(RUN_BACKEND stub)
    set(_backend_src stub/platform_stub.cpp)
endif()
list(APPEND RUN_BACKEND_SOURCES ${_backend_src})

# Filesystem helpers (M0.7): exe-relative asset root, shared by every backend of an OS
# family (src/platform/fs/). Optional until the file exists.
if(WIN32)
    set(_fs_src fs/fs_win.cpp)
else()
    set(_fs_src fs/fs_posix.cpp)
endif()
if(EXISTS ${_platform_dir}/${_fs_src})
    list(APPEND RUN_BACKEND_SOURCES ${_fs_src})
endif()

unset(_platform_dir)
unset(_backend_src)
unset(_fs_src)
