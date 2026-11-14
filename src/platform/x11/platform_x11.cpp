#include "platform/fs/fs.hpp"
#include "platform/platform.hpp"

#include <GL/glx.h>

#include <X11/XKBlib.h>
#include <array>
#include <cstring>
#include <ctime>
#include <iostream>
#include <optional>

namespace platform {

namespace {

std::optional<Key> keyFromKeysym(KeySym ks) noexcept {
    switch (ks) {
    case XK_Left:
        return Key::Left;
    case XK_Right:
        return Key::Right;
    case XK_Up:
        return Key::Up;
    case XK_Down:
        return Key::Down;
    case XK_space:
        return Key::Space;
    case XK_Escape:
        return Key::Escape;
    case XK_Return:
        return Key::Enter;
    case XK_r:
        return Key::R;
    case XK_q:
        return Key::Q;
    case XK_F1:
        return Key::F1;
    default:
        return std::nullopt;
    }
}

// Xlib error handlers are plain C callbacks with no user-data pointer.
bool g_xError = false; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

int xErrorHandler(Display* /*display*/, XErrorEvent* /*event*/) noexcept {
    g_xError = true;
    return 0;
}

/** The Linux backend: Xlib window + GLX context, keys from XKeyEvent, CLOCK_MONOTONIC. */
class PlatformX11 final : public Platform {
public:
    [[nodiscard]] bool init(const WindowDesc& desc) override;

    void pollEvents(InputState& input) override;
    void swapBuffers() override;

    void* glGetProcAddress(const char* name) override;

    [[nodiscard]] Dimension framebufferSize() const override;
    [[nodiscard]] bool shouldClose() const override;
    [[nodiscard]] double now() const override;
    [[nodiscard]] std::string assetRoot() const override;

    ~PlatformX11() override;

private:
    Display* display_{nullptr};
    Window window_{0};
    Colormap colormap_{0};
    Atom wmDeleteWindow_{0};
    GLXContext context_{nullptr};
    PFNGLXSWAPINTERVALEXTPROC glXSwapIntervalEXT_{nullptr};
    InputState inputState_{};
    bool shouldClose_{false};

    void onKey(KeySym ks, bool down) noexcept;
    void onMouseMove(float x, float y) noexcept;
    void onMouseButton(unsigned int button, bool down) noexcept;
    void onMouseScroll(float notches) noexcept;
};

bool PlatformX11::init(const WindowDesc& desc) {
    display_ = XOpenDisplay(nullptr);
    if (!display_) {
        std::cerr << "x11: failed to open X display\n";
        return false;
    }

    const int screen = DefaultScreen(display_);
    const Window rootWindow = RootWindow(display_, screen);

    const std::array<int, 17> fbAttribs = {
        GLX_X_RENDERABLE,
        True,
        GLX_DRAWABLE_TYPE,
        GLX_WINDOW_BIT,
        GLX_RENDER_TYPE,
        GLX_RGBA_BIT,
        GLX_DOUBLEBUFFER,
        True,
        GLX_RED_SIZE,
        8,
        GLX_GREEN_SIZE,
        8,
        GLX_BLUE_SIZE,
        8,
        GLX_DEPTH_SIZE,
        24,
        None,
    };

    int count = 0;
    GLXFBConfig* configs = glXChooseFBConfig(display_, screen, fbAttribs.data(), &count);
    if (!configs || count == 0) {
        std::cerr << "x11: failed to choose a GLX framebuffer config\n";
        return false;
    }

    const GLXFBConfig config = configs[0];
    XFree(static_cast<void*>(configs));

    XVisualInfo* vi = glXGetVisualFromFBConfig(display_, config);
    if (!vi) {
        std::cerr << "x11: failed to get a visual from the framebuffer config\n";
        return false;
    }

    colormap_ = XCreateColormap(display_, rootWindow, vi->visual, AllocNone);

    XSetWindowAttributes swa{};
    swa.colormap = colormap_;
    swa.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                     PointerMotionMask | StructureNotifyMask;
    window_ =
        XCreateWindow(display_, rootWindow, 0, 0, static_cast<unsigned int>(desc.dimension.width),
                      static_cast<unsigned int>(desc.dimension.height), 0, vi->depth, InputOutput,
                      vi->visual, CWColormap | CWEventMask, &swa);
    XFree(vi);

    if (window_ == 0) {
        std::cerr << "x11: failed to create window\n";
        return false;
    }

    XStoreName(display_, window_, desc.title);

    wmDeleteWindow_ = XInternAtom(display_, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display_, window_, &wmDeleteWindow_, 1);

    XkbSetDetectableAutoRepeat(display_, True, nullptr);
    XMapWindow(display_, window_);
    XFlush(display_);

    using CreateContextFn = PFNGLXCREATECONTEXTATTRIBSARBPROC;
    auto createContext = reinterpret_cast<CreateContextFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));
    if (!createContext) {
        std::cerr << "x11: glXCreateContextAttribsARB not available\n";
        return false;
    }

    const std::array<int, 7> ctxAttribs = {
        GLX_CONTEXT_MAJOR_VERSION_ARB,
        4,
        GLX_CONTEXT_MINOR_VERSION_ARB,
        1,
        GLX_CONTEXT_PROFILE_MASK_ARB,
        GLX_CONTEXT_CORE_PROFILE_BIT_ARB,
        None,
    };
    g_xError = false;
    auto* oldHandler = XSetErrorHandler(xErrorHandler);
    context_ = createContext(display_, config, nullptr, True, ctxAttribs.data());
    XSync(display_, False);
    XSetErrorHandler(oldHandler);

    if (!context_ || g_xError) {
        std::cerr << "x11: failed to create a GLX 4.1 core context "
                  << (g_xError ? "(X error from the driver)" : "(null context)")
                  << ", try LIBGL_ALWAYS_SOFTWARE=1\n";
        return false;
    }

    if (glXMakeCurrent(display_, window_, context_) == False) {
        std::cerr << "x11: failed to make the GLX context current\n";
        return false;
    }

    const char* exts = glXQueryExtensionsString(display_, screen);
    if (exts != nullptr && std::strstr(exts, "GLX_EXT_swap_control") != nullptr) {
        glXSwapIntervalEXT_ = reinterpret_cast<PFNGLXSWAPINTERVALEXTPROC>(
            glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXSwapIntervalEXT")));
    }
    if (glXSwapIntervalEXT_ != nullptr) {
        glXSwapIntervalEXT_(display_, window_, desc.vsync ? 1 : 0);
    }

    return true; // main prints the GL version once the loader is up
}

// NOLINTBEGIN(cppcoreguidelines-pro-type-union-access): XEvent is a tagged union by API design
void PlatformX11::pollEvents(InputState& inputState) {
    inputState_.pressed.fill(false);
    inputState_.mouse.dx = 0.0F;
    inputState_.mouse.dy = 0.0F;
    inputState_.mouse.scroll = 0.0F;

    while (XPending(display_) > 0) {
        XEvent e{};
        XNextEvent(display_, &e);
        switch (e.type) {
        case KeyPress: {
            onKey(XLookupKeysym(&e.xkey, 0), true);
        } break;
        case KeyRelease: {
            onKey(XLookupKeysym(&e.xkey, 0), false);
        } break;
        case ClientMessage: {
            if (static_cast<Atom>(e.xclient.data.l[0]) == wmDeleteWindow_) {
                shouldClose_ = true;
            }
        } break;
        case MotionNotify: {
            onMouseMove(static_cast<float>(e.xmotion.x), static_cast<float>(e.xmotion.y));
        } break;
        case ButtonPress: {
            onMouseButton(e.xbutton.button, /*down=*/true);
        } break;
        case ButtonRelease: {
            onMouseButton(e.xbutton.button, /*down=*/false);
        } break;
        default:
            break;
        }
    }
    inputState = inputState_;
}
// NOLINTEND(cppcoreguidelines-pro-type-union-access)

void PlatformX11::swapBuffers() {
    glXSwapBuffers(display_, window_);
}

void* PlatformX11::glGetProcAddress(const char* name) {
    return reinterpret_cast<void*>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(name)));
}

Dimension PlatformX11::framebufferSize() const {
    XWindowAttributes a{};
    XGetWindowAttributes(display_, window_, &a);
    return {
        .width = a.width,
        .height = a.height,
    };
}

bool PlatformX11::shouldClose() const {
    return shouldClose_;
}

double PlatformX11::now() const {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + (static_cast<double>(ts.tv_nsec) * 1e-9);
}

std::string PlatformX11::assetRoot() const {
    return platform::fs::assetRoot();
}

void PlatformX11::onKey(KeySym ks, bool down) noexcept {
    auto key = keyFromKeysym(ks);
    if (!key) {
        return;
    }
    const auto i = keyIndex(*key);
    const bool repeat = down && inputState_.down[i];
    inputState_.down[i] = down;
    if (down && !repeat) {
        inputState_.pressed[i] = true;
    }
}

void PlatformX11::onMouseMove(float x, float y) noexcept {
    inputState_.mouse.dx += x - inputState_.mouse.x;
    inputState_.mouse.dy += y - inputState_.mouse.y;
    inputState_.mouse.x = x;
    inputState_.mouse.y = y;
}

void PlatformX11::onMouseButton(unsigned int button, bool down) noexcept {
    switch (button) {
    case Button1:
        inputState_.mouse.leftButtonDown = down;
        break;
    case Button3:
        inputState_.mouse.rightButtonDown = down;
        break;
    case Button4: // wheel away from the user
        if (down) {
            onMouseScroll(1.0F);
        }
        break;
    case Button5: // wheel toward the user
        if (down) {
            onMouseScroll(-1.0F);
        }
        break;
    default:
        break;
    }
}

void PlatformX11::onMouseScroll(float notches) noexcept {
    inputState_.mouse.scroll += notches;
}

PlatformX11::~PlatformX11() {
    if (context_) {
        glXMakeCurrent(display_, None, nullptr);
        glXDestroyContext(display_, context_);
    }
    if (window_ != 0) {
        XDestroyWindow(display_, window_);
    }
    if (colormap_ != 0) {
        XFreeColormap(display_, colormap_);
    }
    if (display_) {
        XCloseDisplay(display_);
    }
}

} // namespace

std::unique_ptr<Platform> createPlatform() {
    return std::make_unique<PlatformX11>();
}

} // namespace platform
