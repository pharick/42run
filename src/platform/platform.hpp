#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace platform {

/** A size in pixels. */
struct Dimension {
    int width{0};
    int height{0};
};

/** What init() creates: the initial window size in points, its title and the swap interval. */
struct WindowDesc {
    Dimension dimension{
        .width = 1280,
        .height = 720,
    };
    const char* title{"42run"};
    bool vsync{true}; // swap interval 1 when true, else 0
};

// KeyMap (one table per backend, nothing else leaks out):
//   Key      macOS kVK_*        Win32 VK_*     X11 XK_*
//   Left     kVK_LeftArrow      VK_LEFT        XK_Left
//   Right    kVK_RightArrow     VK_RIGHT       XK_Right
//   Up       kVK_UpArrow        VK_UP          XK_Up
//   Down     kVK_DownArrow      VK_DOWN        XK_Down
//   Space    kVK_Space          VK_SPACE       XK_space
//   Escape   kVK_Escape         VK_ESCAPE      XK_Escape
//   Enter    kVK_Return         VK_RETURN      XK_Return
//   R        kVK_ANSI_R         'R'            XK_r
//   Q        kVK_ANSI_Q         'Q'            XK_q
//   F1       kVK_F1             VK_F1          XK_F1

/** The keys the game reads; Count is the array size, not a key. */
enum class Key : std::uint8_t { Left, Right, Up, Down, Space, Escape, Enter, R, Q, F1, Count };

inline constexpr std::size_t kKeyCount = static_cast<std::size_t>(Key::Count);

/** The index of `key` in the InputState arrays. */
constexpr std::size_t keyIndex(Key key) noexcept {
    return static_cast<std::size_t>(key);
}

/** Mouse position and motion in window points; reserved for the M3.8 orbit walk. */
struct MouseState {
    float x{0.0F};
    float y{0.0F};
    float dx{0.0F};     // motion since the previous poll
    float dy{0.0F};     // motion since the previous poll
    float scroll{0.0F}; // wheel steps since the previous poll
    bool leftButtonDown{false};
    bool rightButtonDown{false};
};

/** Input as of the last pollEvents; `pressed` flags are edges, `down` flags are levels. */
struct InputState {
    std::array<bool, kKeyCount> down{};    // held during this poll
    std::array<bool, kKeyCount> pressed{}; // went down since previous poll
    MouseState mouse{};                    // mouse state during this poll
};

/**
 * The window, GL 4.1 core context, input and clock of one backend (cocoa, win32, x11, or the stub
 * for builds without a windowing system). Call init() first; then once per frame pollEvents(),
 * draw, swapBuffers(). Backends print their own failures.
 */
class Platform {
public:
    Platform() = default;

    Platform(Platform const&) = delete;
    Platform(Platform&&) = delete;

    Platform& operator=(Platform const&) = delete;
    Platform& operator=(Platform&&) = delete;

    virtual ~Platform() = default;

    /**
     * Creates the window and makes a GL 4.1 core context current; prints the reason and returns
     * false on failure.
     */
    [[nodiscard]] virtual bool init(const WindowDesc& desc) = 0;

    /**
     * Pumps the OS event queue and rewrites `input`: `down` as held now, `pressed` as went down
     * since the previous poll.
     */
    virtual void pollEvents(InputState& input) = 0;
    /** Presents the back buffer, honouring WindowDesc::vsync. */
    virtual void swapBuffers() = 0;

    /** The GL entry point called `name`, or null when the driver lacks it. */
    virtual void* glGetProcAddress(const char* name) = 0;

    /** The drawable size in pixels (not points: HiDPI counts). */
    [[nodiscard]] virtual Dimension framebufferSize() const = 0;
    /** True once the user asked to close the window. */
    [[nodiscard]] virtual bool shouldClose() const = 0;
    /** Monotonic clock in seconds; only differences are meaningful. */
    [[nodiscard]] virtual double now() const = 0;
    /**
     * The assets/ directory next to the executable (inside the app bundle on macOS); empty on
     * failure.
     */
    [[nodiscard]] virtual std::string assetRoot() const = 0;
};

/** The backend this build was compiled with; never null. */
std::unique_ptr<Platform> createPlatform();

} // namespace platform
