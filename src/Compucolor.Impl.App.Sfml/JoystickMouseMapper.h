#pragma once

#include <cstdint>

#include <Compucolor/Joystick/IJoystickEmulator.h>

namespace Compucolor::Impl::App::Sfml
{
    // Window-pixel rectangle occupied by the emulated 384x256 screen. The
    // joystick and the SFML display use the same letterbox geometry.
    struct ScreenViewport {
        float left = 0.f;
        float top = 0.f;
        float width = 1.f;
        float height = 1.f;
    };

    [[nodiscard]] ScreenViewport LetterboxViewport(
        int windowWidth,
        int windowHeight
    ) noexcept;

    // SFML viewports use 0..1 coordinates, while the joystick mapper uses
    // window pixels. Both are derived from the same letterbox rectangle.
    struct NormalizedScreenViewport {
        float left = 0.f;
        float top = 0.f;
        float width = 1.f;
        float height = 1.f;
    };

    [[nodiscard]] NormalizedScreenViewport NormalizedLetterboxViewport(
        int windowWidth,
        int windowHeight
    ) noexcept;

    // Converts host mouse coordinates into the joystick's 8-bit DAC values.
    // Kept free of SFML types so the mapping can be unit-tested directly.
    class JoystickMouseMapper {
        public:
            void SetPointer(int x, int y) noexcept;
            void SetFire(bool pressed) noexcept;
            void ReleaseFire() noexcept;

            [[nodiscard]] Compucolor::Joystick::JoystickState Sample(
                const ScreenViewport& viewport
            ) const noexcept;

        private:
            int _x = 0;
            int _y = 0;
            bool _fire = false;
    };
}
