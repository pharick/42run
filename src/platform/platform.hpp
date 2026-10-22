#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

struct Dimension {
    int width{0};
    int height{0};
};

struct WindowDesc {
    Dimension dimension{
        .width = 1280,
        .height = 720,
    };
    const char* title{"42run"};
    bool vsync{true};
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
//   F1       kVK_F1             VK_F1          XK_F1

enum class Key : std::uint8_t { Left, Right, Up, Down, Space, Escape, Enter, R, F1, Count };

inline constexpr std::size_t kKeyCount = static_cast<std::size_t>(Key::Count);

constexpr std::size_t keyIndex(Key key) noexcept {
    return static_cast<std::size_t>(key);
}

struct MouseState {
    float x{0.0F};
    float y{0.0F};
    float dx{0.0F};
    float dy{0.0F};
    float scroll{0.0F};
    bool leftButtonDown{false};
    bool rightButtonDown{false};
};

struct InputState {
    std::array<bool, kKeyCount> down{};    // held during this poll
    std::array<bool, kKeyCount> pressed{}; // went down since previous poll
    MouseState mouse{};                    // mouse state during this poll
};

class Platform {
public:
    Platform() = default;

    Platform(Platform const&) = delete;
    Platform(Platform&&) = delete;

    Platform& operator=(Platform const&) = delete;
    Platform& operator=(Platform&&) = delete;

    virtual ~Platform() = default;

    [[nodiscard]] virtual bool init(const WindowDesc& desc) = 0;

    virtual void pollEvents(InputState& input) = 0;
    virtual void swapBuffers() = 0;

    virtual void* glGetProcAddress(const char* name) = 0;

    [[nodiscard]] virtual Dimension framebufferSize() const = 0;
    [[nodiscard]] virtual bool shouldClose() const = 0;
    [[nodiscard]] virtual double now() const = 0;
    [[nodiscard]] virtual std::string assetRoot() const = 0;
};

std::unique_ptr<Platform> createPlatform();
