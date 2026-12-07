#include "JoystickMouseMapper.h"

#include <algorithm>
#include <cmath>

using Compucolor::Impl::App::Sfml::JoystickMouseMapper;
using Compucolor::Impl::App::Sfml::NormalizedScreenViewport;
using Compucolor::Impl::App::Sfml::ScreenViewport;
using Compucolor::Joystick::JoystickState;

namespace
{
    constexpr float ScreenAspect = 384.f / 256.f;
    constexpr float MaximumDac = 255.f;
}

ScreenViewport Compucolor::Impl::App::Sfml::LetterboxViewport(
    const int windowWidth,
    const int windowHeight
) noexcept
{
    if (windowWidth <= 0 || windowHeight <= 0)
    {
        return {};
    }

    const float width = static_cast<float>(windowWidth);
    const float height = static_cast<float>(windowHeight);
    const float windowAspect = width / height;

    if (windowAspect > ScreenAspect)
    {
        const float screenWidth = ScreenAspect * height;
        return { (width - screenWidth) / 2.f, 0.f, screenWidth, height };
    }

    const float screenHeight = width / ScreenAspect;
    return { 0.f, (height - screenHeight) / 2.f, width, screenHeight };
}

NormalizedScreenViewport Compucolor::Impl::App::Sfml::NormalizedLetterboxViewport(
    const int windowWidth,
    const int windowHeight
) noexcept
{
    if (windowWidth <= 0 || windowHeight <= 0)
    {
        return {};
    }

    const auto screen = LetterboxViewport(windowWidth, windowHeight);
    const auto width = static_cast<float>(windowWidth);
    const auto height = static_cast<float>(windowHeight);

    return {
        screen.left / width,
        screen.top / height,
        screen.width / width,
        screen.height / height
    };
}

void JoystickMouseMapper::SetPointer(const int x, const int y) noexcept
{
    _x = x;
    _y = y;
}

void JoystickMouseMapper::SetFire(const bool pressed) noexcept
{
    _fire = pressed;
}

void JoystickMouseMapper::ReleaseFire() noexcept
{
    _fire = false;
}

JoystickState JoystickMouseMapper::Sample(const ScreenViewport& viewport) const noexcept
{
    if (viewport.width <= 0.f || viewport.height <= 0.f)
    {
        return { 0, 255, _fire };
    }

    const float normalizedX = std::clamp(
        (static_cast<float>(_x) - viewport.left) / viewport.width,
        0.f,
        1.f
    );
    const float normalizedY = std::clamp(
        (static_cast<float>(_y) - viewport.top) / viewport.height,
        0.f,
        1.f
    );

    // Match ccemu exactly: round the top-origin Y before inverting it.
    const auto dacX = static_cast<std::uint8_t>(
        std::floor(MaximumDac * normalizedX + 0.5f)
    );
    const auto topOriginY = static_cast<std::uint8_t>(
        std::floor(MaximumDac * normalizedY + 0.5f)
    );
    const auto dacY = static_cast<std::uint8_t>(255U - topOriginY);

    return { dacX, dacY, _fire };
}
