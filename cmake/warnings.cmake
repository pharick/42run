# project_warnings: an INTERFACE target that every library and the executable link against.
# Flags are per compiler family; the Objective-C++ backend gets the same set via OBJCXX.
add_library(project_warnings INTERFACE)

if(MSVC)
    target_compile_options(project_warnings INTERFACE
        /W4             # the plan's baseline
        /permissive-    # standards-conforming parser
        /utf-8
        /Zc:__cplusplus # report the real __cplusplus value
        /w14254         # operator conversion loses bits
        /w14263         # member function hides a virtual
        /w14265         # class with virtuals but non-virtual dtor
        /w14296         # expression is always true/false
        /w14545 /w14546 /w14547 /w14549 /w14555  # misuse of comma / unused expressions
        /w14619         # pragma warning: unknown warning number
        /w14640         # thread-unsafe static local init
        /w14826         # sign-extended conversion
        /w14905 /w14906 # string literal cast to LPSTR / LPWSTR
        /w14928         # illegal copy-initialization
    )
    if(RUN_WARNINGS_AS_ERRORS)
        target_compile_options(project_warnings INTERFACE /WX)
    endif()
else()
    set(_run_warnings
        -Wall -Wextra -Wpedantic       # the plan's baseline
        -Wshadow                       # a local hides another local / member
        -Wnon-virtual-dtor             # Platform has virtuals; its dtor must be virtual
        -Woverloaded-virtual           # hiding a base overload by accident
        -Wold-style-cast               # C casts hide reinterpret_cast on GL offsets
        -Wcast-align
        -Wimplicit-fallthrough
        -Wnull-dereference
        -Wdouble-promotion             # float -> double creep in math code
        -Wformat=2
    )
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND _run_warnings
            -Wmisleading-indentation -Wduplicated-cond -Wduplicated-branches -Wlogical-op
            # On ARM, GCC notes every std::pair<float, float> passed by value: its calling
            # convention changed in GCC 10.1. Everything here is built by one compiler, so
            # the note says nothing about this project.
            -Wno-psabi)
    endif()
    # -Wconversion / -Wsign-conversion are deliberately off: GLsizei/size_t/float mixing
    # would need a cast on nearly every GL call. Turn them on per target if you want the drill.

    # $<COMPILE_LANGUAGE:...> keeps the flags off any C or resource files that appear later.
    target_compile_options(project_warnings INTERFACE
        "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:${_run_warnings}>")
    if(RUN_WARNINGS_AS_ERRORS)
        target_compile_options(project_warnings INTERFACE
            "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-Werror>")
    endif()
    unset(_run_warnings)
endif()
