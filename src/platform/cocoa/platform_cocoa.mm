#include "platform/input_tracker.hpp"
#include "platform/platform.hpp"

#import <Carbon/Carbon.h> // the kVK_* key codes
#import <Cocoa/Cocoa.h>
#include <array>
#include <ctime>
#include <dlfcn.h>
#include <iostream>
#include <optional>

namespace platform {

namespace {

class PlatformCocoa;

} // namespace

} // namespace platform

@interface RunView : NSView
@property(nonatomic, assign) platform::PlatformCocoa* owner;
@end

@interface RunWindowDelegate : NSObject <NSWindowDelegate>
@property(nonatomic, assign) platform::PlatformCocoa* owner;
@end

namespace platform {

namespace {

/** A precise scroll comes in points; this many of them count as one wheel notch. */
constexpr CGFloat kPointsPerNotch{10.0};

std::optional<Key> keyFromKeyCode(unsigned int keyCode) noexcept {
    switch (keyCode) {
    case kVK_LeftArrow:
        return Key::Left;
    case kVK_RightArrow:
        return Key::Right;
    case kVK_UpArrow:
        return Key::Up;
    case kVK_DownArrow:
        return Key::Down;
    case kVK_Space:
        return Key::Space;
    case kVK_Escape:
        return Key::Escape;
    case kVK_Return:
        return Key::Enter;
    case kVK_ANSI_Q:
        return Key::Q;
    case kVK_F1:
        return Key::F1;
    default:
        return std::nullopt;
    }
}

/** The macOS backend: NSWindow + NSOpenGLContext, keys from NSEvent, CLOCK_MONOTONIC. */
class PlatformCocoa final : public Platform {
public:
    [[nodiscard]] bool init(const WindowDesc& desc) override;

    void pollEvents(InputState& input) override;
    void swapBuffers() override;

    void* glGetProcAddress(const char* name) override;

    [[nodiscard]] Dimension framebufferSize() const override;
    [[nodiscard]] bool shouldClose() const override;
    [[nodiscard]] double now() const override;

    // The hooks RunView and RunWindowDelegate call; public because those are not C++ friends.
    void onKey(unsigned int keyCode, bool down, bool repeat) noexcept;
    void onMouseMove(float x, float y) noexcept;
    void onMouseButton(bool left, bool down) noexcept;
    void onMouseScroll(float notches) noexcept;

    void onClose();
    void onResize();

private:
    NSWindow* window_{nil};
    RunView* view_{nil};
    RunWindowDelegate* windowDelegate_{nil};
    NSOpenGLContext* glContext_{nil};
    InputTracker input_{};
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
    [window_ setAcceptsMouseMovedEvents:YES];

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
        std::cerr << "cocoa: failed to create NSOpenGLPixelFormat\n";
        return false;
    }

    glContext_ = [[NSOpenGLContext alloc] initWithFormat:pixelFormat shareContext:nil];

    if (glContext_ == nil) {
        std::cerr << "cocoa: failed to create NSOpenGLContext\n";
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

    return true; // main prints the GL version once the loader is up
}

void PlatformCocoa::pollEvents(InputState& input) {
    input_.beginPoll();

    @autoreleasepool {
        while (NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                   untilDate:[NSDate distantPast]
                                                      inMode:NSDefaultRunLoopMode
                                                     dequeue:YES]) {
            [NSApp sendEvent:event];
        }
    }

    input = input_.state();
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

void PlatformCocoa::onKey(unsigned int keyCode, bool down, bool repeat) noexcept {
    if (repeat) {
        return; // a held key is one press
    }
    if (const std::optional<Key> key = keyFromKeyCode(keyCode)) {
        input_.key(*key, down);
    }
}

void PlatformCocoa::onMouseMove(float x, float y) noexcept {
    input_.mouseMove(x, y);
}

void PlatformCocoa::onMouseButton(bool left, bool down) noexcept {
    input_.mouseButton(left, down);
}

void PlatformCocoa::onMouseScroll(float notches) noexcept {
    input_.scroll(notches);
}

void PlatformCocoa::onClose() {
    shouldClose_ = true;
}

void PlatformCocoa::onResize() {
    [glContext_ update];
}

} // namespace

} // namespace platform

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
- (void)mouseDown:(NSEvent*)event {
    _owner->onMouseButton(/*left=*/true, /*down=*/true);
}
- (void)mouseUp:(NSEvent*)event {
    _owner->onMouseButton(/*left=*/true, /*down=*/false);
}
- (void)rightMouseDown:(NSEvent*)event {
    _owner->onMouseButton(/*left=*/false, /*down=*/true);
}
- (void)rightMouseUp:(NSEvent*)event {
    _owner->onMouseButton(/*left=*/false, /*down=*/false);
}
- (void)forwardMouse:(NSEvent*)event {
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    _owner->onMouseMove(static_cast<float>(p.x), static_cast<float>(self.bounds.size.height - p.y));
}
- (void)mouseMoved:(NSEvent*)event {
    [self forwardMouse:event];
}
- (void)mouseDragged:(NSEvent*)event {
    [self forwardMouse:event];
}
- (void)rightMouseDragged:(NSEvent*)event {
    [self forwardMouse:event];
}
- (void)scrollWheel:(NSEvent*)event {
    const CGFloat lines = event.hasPreciseScrollingDeltas
                              ? event.scrollingDeltaY / platform::kPointsPerNotch
                              : event.scrollingDeltaY;
    _owner->onMouseScroll(static_cast<float>(lines));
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

namespace platform {

std::unique_ptr<Platform> createPlatform() {
    return std::make_unique<PlatformCocoa>();
}

} // namespace platform
