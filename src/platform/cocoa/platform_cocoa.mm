#include "platform/fs/fs.hpp"
#include "platform/platform.hpp"

#import <Cocoa/Cocoa.h>
#include <array>
#include <ctime>
#include <dlfcn.h>
#include <iostream>
#include <optional>

namespace {

class PlatformCocoa;

}

@interface RunView : NSView
@property(nonatomic, assign) PlatformCocoa* owner;
@end

@interface RunWindowDelegate : NSObject <NSWindowDelegate>
@property(nonatomic, assign) PlatformCocoa* owner;
@end

namespace {

std::optional<Key> keyFromKeyCode(unsigned int keyCode) noexcept {
    switch (keyCode) {
    case 0x7B:
        return Key::Left;
    case 0x7C:
        return Key::Right;
    case 0x7E:
        return Key::Up;
    case 0x7D:
        return Key::Down;
    case 0x31:
        return Key::Space;
    case 0x35:
        return Key::Escape;
    case 0x24:
        return Key::Enter;
    case 0x0F:
        return Key::R;
    case 0x7A:
        return Key::F1;
    default:
        return std::nullopt;
    }
}

class PlatformCocoa final : public Platform {
public:
    [[nodiscard]] bool init(const WindowDesc& desc) override;

    void pollEvents(InputState& input) override;
    void swapBuffers() override;

    void* glGetProcAddress(const char* name) override;

    [[nodiscard]] Dimension framebufferSize() const override;
    [[nodiscard]] bool shouldClose() const override;
    [[nodiscard]] double now() const override;
    [[nodiscard]] std::string assetRoot() const override;

    void onKey(unsigned int keyCode, bool down, bool isRepeat);
    void onClose();
    void onResize();

private:
    NSWindow* window_{nil};
    RunView* view_{nil};
    RunWindowDelegate* windowDelegate_{nil};
    NSOpenGLContext* glContext_{nil};
    InputState inputState_{};
    bool shouldClose_{false};
};

bool PlatformCocoa::init(const WindowDesc& desc) {
    NSApplication* app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    [app finishLaunching];

    NSRect rect = NSMakeRect(0, 0, desc.dimension.width, desc.dimension.height);
    window_ = [[NSWindow alloc]
        initWithContentRect:rect
                  styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                            NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                    backing:NSBackingStoreBuffered
                      defer:NO];
    window_.title = [NSString stringWithUTF8String:desc.title];
    window_.releasedWhenClosed = NO;
    [window_ center];

    view_ = [[RunView alloc] initWithFrame:rect];
    view_.owner = this;
    view_.wantsBestResolutionOpenGLSurface = YES;
    window_.contentView = view_;

    std::array<NSOpenGLPixelFormatAttribute, 11> attrs = {
        NSOpenGLPFAOpenGLProfile,
        NSOpenGLProfileVersion4_1Core,
        NSOpenGLPFADoubleBuffer,
        NSOpenGLPFAColorSize,
        24,
        NSOpenGLPFAAlphaSize,
        8,
        NSOpenGLPFADepthSize,
        24,
        NSOpenGLPFAAccelerated,
        0,
    };

    NSOpenGLPixelFormat* pixelFormat =
        [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs.data()];

    if (pixelFormat == nil) {
        std::cerr << "Failed to create NSOpenGLPixelFormat\n";
        return false;
    }

    glContext_ = [[NSOpenGLContext alloc] initWithFormat:pixelFormat shareContext:nil];

    if (glContext_ == nil) {
        std::cerr << "Failed to create NSOpenGLContext\n";
        return false;
    }

    windowDelegate_ = [[RunWindowDelegate alloc] init];
    windowDelegate_.owner = this;
    window_.delegate = windowDelegate_;

    [window_ makeKeyAndOrderFront:nil];
    [window_ makeFirstResponder:view_];
    [app activateIgnoringOtherApps:YES];
    [glContext_ setView:view_];
    [glContext_ update];
    [glContext_ makeCurrentContext];

    GLint interval = desc.vsync ? 1 : 0;
    [glContext_ setValues:&interval forParameter:NSOpenGLContextParameterSwapInterval];

    using GetStringFn = const unsigned char* (*)(unsigned int);
    auto getString = reinterpret_cast<GetStringFn>(glGetProcAddress("glGetString"));
    if (getString == nullptr) {
        std::cerr << "Failed to get glGetString function pointer\n";
        return false;
    }

    const unsigned char* version = getString(0x1F02);

    if (version == nullptr) {
        std::cerr << "Failed to get OpenGL version\n";
        return false;
    }

    std::cout << "OpenGL version: " << version << "\n";

    return true;
}

void PlatformCocoa::pollEvents(InputState& input) {
    inputState_.pressed.fill(false);

    @autoreleasepool {
        while (NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                   untilDate:[NSDate distantPast]
                                                      inMode:NSDefaultRunLoopMode
                                                     dequeue:YES]) {
            [NSApp sendEvent:event];
        }
    }

    input = inputState_;
}

void PlatformCocoa::swapBuffers() {
    [glContext_ flushBuffer];
}

void* PlatformCocoa::glGetProcAddress(const char* name) {
    return dlsym(RTLD_DEFAULT, name);
}

Dimension PlatformCocoa::framebufferSize() const {
    NSRect backingRect = [view_ convertRectToBacking:view_.bounds];
    return {
        .width = static_cast<int>(backingRect.size.width),
        .height = static_cast<int>(backingRect.size.height),
    };
}

bool PlatformCocoa::shouldClose() const {
    return shouldClose_;
}

double PlatformCocoa::now() const {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + (static_cast<double>(ts.tv_nsec) * 1e-9);
}

std::string PlatformCocoa::assetRoot() const {
    return platform::fs::assetRoot();
}

void PlatformCocoa::onKey(unsigned int keyCode, bool down, bool isRepeat) {
    if (isRepeat) {
        return;
    }

    auto key = keyFromKeyCode(keyCode);

    if (!key) {
        return;
    }

    auto i = keyIndex(*key);
    inputState_.down[i] = down;

    if (down) {
        inputState_.pressed[i] = true;
    }
}

void PlatformCocoa::onClose() {
    shouldClose_ = true;
}

void PlatformCocoa::onResize() {
    [glContext_ update];
}

} // namespace

@implementation RunView
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (void)keyDown:(NSEvent*)event {
    _owner->onKey(event.keyCode, /*down=*/true, event.isARepeat);
}
- (void)keyUp:(NSEvent*)event {
    _owner->onKey(event.keyCode, /*down=*/false, event.isARepeat);
}
@end

@implementation RunWindowDelegate
- (BOOL)windowShouldClose:(NSWindow*)sender {
    _owner->onClose();
    return NO;
}
- (void)windowDidResize:(NSNotification*)notification {
    _owner->onResize();
}
- (void)windowDidChangeBackingProperties:(NSNotification*)notification {
    _owner->onResize();
}
@end

std::unique_ptr<Platform> createPlatform() {
    return std::make_unique<PlatformCocoa>();
}
