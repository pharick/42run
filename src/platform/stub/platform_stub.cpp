#include "platform/fs/fs.hpp"
#include "platform/platform.hpp"

namespace platform {

namespace {

/** The backend for builds without a windowing system: init() fails, everything else is inert. */
class PlatformStub final : public Platform {
public:
    [[nodiscard]] bool init(const WindowDesc& desc) override;

    void pollEvents(InputState& input) override;
    void swapBuffers() override;

    void* glGetProcAddress(const char* name) override;

    [[nodiscard]] Dimension framebufferSize() const override;
    [[nodiscard]] bool shouldClose() const override;
    [[nodiscard]] double now() const override;
    [[nodiscard]] std::string assetRoot() const override;
};

bool PlatformStub::init(const WindowDesc& /*desc*/) {
    return false;
}

void PlatformStub::pollEvents(InputState& /*input*/) {}

void PlatformStub::swapBuffers() {}

void* PlatformStub::glGetProcAddress(const char* /*name*/) {
    return nullptr;
}

Dimension PlatformStub::framebufferSize() const {
    return {
        .width = 0,
        .height = 0,
    };
}

bool PlatformStub::shouldClose() const {
    return true;
}

double PlatformStub::now() const {
    return 0.0;
}

std::string PlatformStub::assetRoot() const {
    return platform::fs::assetRoot();
}

} // namespace

std::unique_ptr<Platform> createPlatform() {
    return std::make_unique<PlatformStub>();
}

} // namespace platform
