#pragma once

#include <mutex>

#include <boost/json.hpp>

#include <Compucolor/Joystick/IJoystickEmulator.h>

namespace Compucolor::Common
{
    class IPluginManager;
}

namespace Compucolor::Impl::Joystick
{
    // Thread-safe joystick state shared between the host event thread and the
    // CPU thread. Reads never block on the scheduler beyond a short mutex lock.
    class JoystickEmulator final: public Compucolor::Joystick::IJoystickEmulator {
        public:
            void Start() override;
            void Stop() override;

            std::unique_ptr<boost::json::value> SaveState() override;
            void LoadState(std::shared_ptr<boost::json::value> value) override;

            void Reset() override;

            void SetEnabled(bool enabled) override;
            [[nodiscard]] bool IsEnabled() const override;

            void SetState(std::uint8_t x, std::uint8_t y, bool fire) override;
            [[nodiscard]] Compucolor::Joystick::JoystickState GetState() const override;

            static std::shared_ptr<Compucolor::Joystick::IJoystickEmulator> Creator(
                Compucolor::Common::IPluginManager* manager
            );

        private:
            mutable std::mutex _mutex;
            bool _enabled = false;
            Compucolor::Joystick::JoystickState _state{};
    };
}
