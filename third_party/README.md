# third_party

Khronos API specification headers only — declarations and typedefs, no code and no library.
They supply the GL 4.1 function pointer typedefs (`PFNGL...PROC`) and enums for the
hand-written loader in `src/engine/gl/`; MSVC's SDK does not ship them.

| File                                                         | Source                                                     |
| ------------------------------------------------------------ | ---------------------------------------------------------- |
| `GL/glcorearb.h`, `GL/glext.h`, `GL/wglext.h`, `GL/glxext.h` | https://github.com/KhronosGroup/OpenGL-Registry (`api/GL`) |
| `KHR/khrplatform.h`                                          | https://github.com/KhronosGroup/EGL-Registry (`api/KHR`)   |
| `catch2/catch_amalgamated.{hpp,cpp}`                         | https://github.com/catchorg/Catch2 v3.16.1 (`extras/`), BSL-1.0 |

Khronos headers fetched 2026-10-17 from `main` (MIT-style Khronos licence, in each file header).
Catch2 is the test framework only: compiled into the `catch2` static library by `tests/CMakeLists.txt`
and linked into test executables, never into the `42run` binary.
