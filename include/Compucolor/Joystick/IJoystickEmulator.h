#pragma once

#include <cstdint>

#include <Compucolor/Common/IPlugin.h>
#include <Compucolor/Common/IEmulatable.h>
#include <Compucolor/Common/IResetable.h>

namespace Compucolor::Joystick
{
    // Analogue positions use the 8-bit DAC values expected by joystick-aware
    // software: X grows to the right, Y grows upwards, and FIRE is active low
    // on the emulated status port.
    struct JoystickState {
        std::uint8_t x = 0;
        std::uint8_t y = 255;
        bool fire = false;
    };

    // Third-party Compucolor II joystick add-on. The host supplies the mouse
    // position and button state; the bus translates reads of the joystick ports.
    class IJoystickEmulator:
        public Common::IPlugin,
        public Common::IEmulatable,
        public Common::IResetable {
        public:
            ~IJoystickEmulator() override = default;

            // When disabled the joystick ports stay unmapped. This preserves the
            // stock-machine behaviour until the user opts into the add-on.
            virtual void SetEnabled(bool enabled) = 0;

            [[nodiscard]] virtual bool IsEnabled() const = 0;

            virtual void SetState(std::uint8_t x, std::uint8_t y, bool fire) = 0;

            [[nodiscard]] virtual JoystickState GetState() const = 0;
    };
}
