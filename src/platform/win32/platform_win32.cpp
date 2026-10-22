#include "platform/fs/fs.hpp"
#include "platform/platform.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
// GL headers need windows.h first
#include <GL/GL.h>
#include <GL/wglext.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>

namespace {

std::optional<Key> keyFromVirtualKey(WPARAM vk) noexcept {
    switch (vk) {
    case VK_LEFT:
        return Key::Left;
    case VK_RIGHT:
        return Key::Right;
    case VK_UP:
        return Key::Up;
    case VK_DOWN:
        return Key::Down;
    case VK_SPACE:
        return Key::Space;
    case VK_ESCAPE:
        return Key::Escape;
    case VK_RETURN:
        return Key::Enter;
    case 'R':
        return Key::R;
    case VK_F1:
        return Key::F1;
    default:
        return std::nullopt;
    }
}

class PlatformWin32 final : public Platform {
public:
    [[nodiscard]] bool init(const WindowDesc& desc) override;

    void pollEvents(InputState& input) override;
    void swapBuffers() override;

    void* glGetProcAddress(const char* name) override;

    [[nodiscard]] Dimension framebufferSize() const override;
    [[nodiscard]] bool shouldClose() const override;
    [[nodiscard]] double now() const override;
    [[nodiscard]] std::string assetRoot() const override;

    ~PlatformWin32() override;

private:
    HINSTANCE instance_{nullptr};
    ATOM windowClass_{0};
    HWND hwnd_{nullptr};
    HDC hdc_{nullptr};
    HGLRC context_{nullptr};
    PFNWGLCHOOSEPIXELFORMATARBPROC wglChoosePixelFormatARB_{nullptr};
    PFNWGLCREATECONTEXTATTRIBSARBPROC wglCreateContextAttribsARB_{nullptr};
    PFNWGLSWAPINTERVALEXTPROC wglSwapIntervalEXT_{nullptr};
    double qpcPeriod_{0.0};
    InputState inputState_{};
    bool shouldClose_{false};

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    bool loadWglExtensions();

    void onKey(WPARAM vk, bool down, bool repeat) noexcept;
    void onMouseMove(float x, float y) noexcept;
    void onMouseButton(bool left, bool down) noexcept;
    void onMouseScroll(float notches) noexcept;
};

bool PlatformWin32::init(const WindowDesc& desc) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    instance_ = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{
        .cbSize = sizeof(WNDCLASSEXW),
        .style = CS_OWNDC,
        .lpfnWndProc = PlatformWin32::wndProc,
        .hInstance = instance_,
        .hCursor = LoadCursorW(nullptr, IDC_ARROW),
        .lpszClassName = L"42runWindow",
    };

    windowClass_ = RegisterClassExW(&wc);
    if (windowClass_ == 0) {
        std::cerr << "Failed to register window class: " << GetLastError() << "\n";
        return false;
    }

    if (!loadWglExtensions()) {
        std::cerr << "Failed to load WGL extensions\n";
        return false;
    }

    const UINT dpi = GetDpiForSystem();
    RECT rect{
        .left = 0,
        .top = 0,
        .right = MulDiv(desc.dimension.width, static_cast<int>(dpi), 96),
        .bottom = MulDiv(desc.dimension.height, static_cast<int>(dpi), 96),
    };

    AdjustWindowRectExForDpi(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);

    std::wstring title(desc.title,
                       desc.title +
                           std::strlen(desc.title)); // TODO(M5.2): MultiByteToWideChar(CP_UTF8, …)

    hwnd_ = CreateWindowExW(0, wc.lpszClassName, title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                            CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top, nullptr,
                            nullptr, instance_, this);
    if (hwnd_ == nullptr) {
        std::cerr << "Failed to create window: " << GetLastError() << "\n";
        return false;
    }

    hdc_ = GetDC(hwnd_);

    const std::array<int, 15> attribs = {
        WGL_DRAW_TO_WINDOW_ARB,
        GL_TRUE,
        WGL_SUPPORT_OPENGL_ARB,
        GL_TRUE,
        WGL_DOUBLE_BUFFER_ARB,
        GL_TRUE,
        WGL_ACCELERATION_ARB,
        WGL_FULL_ACCELERATION_ARB,
        WGL_PIXEL_TYPE_ARB,
        WGL_TYPE_RGBA_ARB,
        WGL_COLOR_BITS_ARB,
        32,
        WGL_DEPTH_BITS_ARB,
        24,
        0,
    };
    int format = 0;
    UINT count = 0;

    wglChoosePixelFormatARB_(hdc_, attribs.data(), nullptr, 1, &format, &count);
    if (count == 0) {
        std::cerr << "Failed to choose pixel format\n";
        return false;
    }

    PIXELFORMATDESCRIPTOR pfd{};
    DescribePixelFormat(hdc_, format, sizeof(pfd), &pfd);

    if (SetPixelFormat(hdc_, format, &pfd) == FALSE) {
        std::cerr << "Failed to set pixel format:" << GetLastError() << "\n";
        return false;
    }

    const std::array<int, 7> ctx = {
        WGL_CONTEXT_MAJOR_VERSION_ARB,
        4,
        WGL_CONTEXT_MINOR_VERSION_ARB,
        1,
        WGL_CONTEXT_PROFILE_MASK_ARB,
        WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        0,
    };
    context_ = wglCreateContextAttribsARB_(hdc_, nullptr, ctx.data());

    if (context_ == nullptr) {
        std::cerr << "Failed to create OpenGL context\n";
        return false;
    }

    wglMakeCurrent(hdc_, context_);

    if (wglSwapIntervalEXT_) {
        wglSwapIntervalEXT_(desc.vsync ? 1 : 0);
    }

    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);

    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    qpcPeriod_ = 1.0 / static_cast<double>(f.QuadPart);

    using GetStringFn = const unsigned char* (*)(unsigned int);
    auto getString = reinterpret_cast<GetStringFn>(glGetProcAddress("glGetString"));
    if (getString == nullptr) {
        std::cerr << "Failed to get glGetString function pointer\n";
        return false;
    }

    const unsigned char* version = getString(GL_VERSION);

    if (version == nullptr) {
        std::cerr << "Failed to get OpenGL version\n";
        return false;
    }

    std::cout << "OpenGL version: " << version << "\n";

    return true;
}

void PlatformWin32::pollEvents(InputState& inputState) {
    inputState_.pressed.fill(false);
    inputState_.mouse.dx = 0.0F;
    inputState_.mouse.dy = 0.0F;
    inputState_.mouse.scroll = 0.0F;

    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE) != 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    inputState = inputState_;
}

void PlatformWin32::swapBuffers() {
    SwapBuffers(hdc_);
}

void* PlatformWin32::glGetProcAddress(const char* name) {
    auto* p = reinterpret_cast<void*>(wglGetProcAddress(name));
    const auto v = reinterpret_cast<std::intptr_t>(p);
    if (v == 0 || v == 1 || v == 2 || v == 3 || v == -1) {
        p = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"opengl32.dll"), name));
    }
    return p;
}

Dimension PlatformWin32::framebufferSize() const {
    RECT r{};
    GetClientRect(hwnd_, &r);
    return {
        .width = static_cast<int>(r.right - r.left),
        .height = static_cast<int>(r.bottom - r.top),
    };
}

bool PlatformWin32::shouldClose() const {
    return shouldClose_;
}

double PlatformWin32::now() const {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * qpcPeriod_;
}

std::string PlatformWin32::assetRoot() const {
    return platform::fs::assetRoot();
}

PlatformWin32::~PlatformWin32() {
    if (context_) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context_);
    }
    if (hdc_) {
        ReleaseDC(hwnd_, hdc_);
    }
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    if (windowClass_ != 0) {
        UnregisterClassW(L"42runWindow", instance_);
    }
}

LRESULT CALLBACK PlatformWin32::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        // NOLINTNEXTLINE(performance-no-int-to-ptr): WM_NCCREATE passes CREATESTRUCTW* in lParam
        auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = reinterpret_cast<PlatformWin32*>(createStruct->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }

    // NOLINTNEXTLINE(performance-no-int-to-ptr): GWLP_USERDATA is an integer slot by API design
    auto* self = reinterpret_cast<PlatformWin32*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (self != nullptr) {
        return self->handleMessage(hwnd, msg, wParam, lParam);
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT PlatformWin32::handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        bool repeat = (lParam & (1 << 30)) != 0;
        onKey(wParam, true, repeat);
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP: {
        onKey(wParam, false, false);
        return 0;
    }
    case WM_CLOSE: {
        shouldClose_ = true;
        return 0;
    }
    case WM_MOUSEMOVE: {
        onMouseMove(static_cast<float>(GET_X_LPARAM(lParam)),
                    static_cast<float>(GET_Y_LPARAM(lParam)));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        SetCapture(hwnd); // keep receiving moves/up while the drag leaves the client area
        onMouseButton(/*left=*/true, /*down=*/true);
        return 0;
    }
    case WM_LBUTTONUP: {
        onMouseButton(/*left=*/true, /*down=*/false);
        ReleaseCapture();
        return 0;
    }
    case WM_RBUTTONDOWN: {
        SetCapture(hwnd);
        onMouseButton(/*left=*/false, /*down=*/true);
        return 0;
    }
    case WM_RBUTTONUP: {
        onMouseButton(/*left=*/false, /*down=*/false);
        ReleaseCapture();
        return 0;
    }
    case WM_MOUSEWHEEL: {
        onMouseScroll(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) /
                      static_cast<float>(WHEEL_DELTA));
        return 0;
    }
    default: {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    }
}

bool PlatformWin32::loadWglExtensions() {
    HWND dummy = CreateWindowExW(0, L"42runWindow", L"", WS_OVERLAPPEDWINDOW, 0, 0, 1, 1, nullptr,
                                 nullptr, instance_, nullptr);

    if (dummy == nullptr) {
        std::cerr << "Failed to create dummy window: " << GetLastError() << "\n";
        return false;
    }

    HDC dc = GetDC(dummy);

    PIXELFORMATDESCRIPTOR pfd{
        .nSize = sizeof(PIXELFORMATDESCRIPTOR),
        .nVersion = 1,
        .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER,
        .iPixelType = PFD_TYPE_RGBA,
        .cColorBits = 32,
        .cDepthBits = 24,
    };

    int fmt = ChoosePixelFormat(dc, &pfd);
    if (fmt == 0) {
        std::cerr << "Failed to choose pixel format: " << GetLastError() << "\n";
        ReleaseDC(dummy, dc);
        DestroyWindow(dummy);
        return false;
    }

    if (SetPixelFormat(dc, fmt, &pfd) == FALSE) {
        std::cerr << "Failed to set pixel format: " << GetLastError() << "\n";
        ReleaseDC(dummy, dc);
        DestroyWindow(dummy);
        return false;
    }

    HGLRC rc = wglCreateContext(dc);
    if (rc == nullptr) {
        std::cerr << "Failed to create OpenGL context: " << GetLastError() << "\n";
        ReleaseDC(dummy, dc);
        DestroyWindow(dummy);
        return false;
    }

    wglMakeCurrent(dc, rc);

    wglChoosePixelFormatARB_ = reinterpret_cast<PFNWGLCHOOSEPIXELFORMATARBPROC>(
        wglGetProcAddress("wglChoosePixelFormatARB"));
    wglCreateContextAttribsARB_ = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    wglSwapIntervalEXT_ =
        reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(wglGetProcAddress("wglSwapIntervalEXT"));

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc);
    ReleaseDC(dummy, dc);
    DestroyWindow(dummy);

    return wglChoosePixelFormatARB_ != nullptr && wglCreateContextAttribsARB_ != nullptr;
}

void PlatformWin32::onKey(WPARAM vk, bool down, bool repeat) noexcept {
    if (repeat) {
        return;
    }

    auto key = keyFromVirtualKey(vk);

    if (!key) {
        return;
    }

    auto i = keyIndex(*key);
    inputState_.down[i] = down;

    if (down) {
        inputState_.pressed[i] = true;
    }
}

void PlatformWin32::onMouseMove(float x, float y) noexcept {
    inputState_.mouse.dx += x - inputState_.mouse.x;
    inputState_.mouse.dy += y - inputState_.mouse.y;
    inputState_.mouse.x = x;
    inputState_.mouse.y = y;
}

void PlatformWin32::onMouseButton(bool left, bool down) noexcept {
    if (left) {
        inputState_.mouse.leftButtonDown = down;
    } else {
        inputState_.mouse.rightButtonDown = down;
    }
}

void PlatformWin32::onMouseScroll(float notches) noexcept {
    inputState_.mouse.scroll += notches;
}

} // namespace

std::unique_ptr<Platform> createPlatform() {
    return std::make_unique<PlatformWin32>();
}
