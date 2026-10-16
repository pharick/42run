# third_party

Khronos API specification headers only — declarations and typedefs, no code and no library.
They supply the GL 4.1 function pointer typedefs (`PFNGL...PROC`) and enums for the
hand-written loader in `src/engine/gl/`; MSVC's SDK does not ship them.

| File                                                         | Source                                                     |
| ------------------------------------------------------------ | ---------------------------------------------------------- |
| `GL/glcorearb.h`, `GL/glext.h`, `GL/wglext.h`, `GL/glxext.h` | https://github.com/KhronosGroup/OpenGL-Registry (`api/GL`) |
| `KHR/khrplatform.h`                                          | https://github.com/KhronosGroup/EGL-Registry (`api/KHR`)   |

Fetched 2026-10-17 from `main`. Licence: MIT-style Khronos licence, kept in each file header.
