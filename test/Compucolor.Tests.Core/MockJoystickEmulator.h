#pragma once

#include <gmock/gmock.h>

#include <Compucolor/Joystick/IJoystickEmulator.h>

class MockJoystickEmulator: public Compucolor::Joystick::IJoystickEmulator {
    public:
        MOCK_METHOD(void, Start, (), (override));
        MOCK_METHOD(void, Stop, (), (override));
        MOCK_METHOD(std::unique_ptr<boost::json::value>, SaveState, (), (override));
        MOCK_METHOD(void, LoadState, (std::shared_ptr<boost::json::value> state), (override));
        MOCK_METHOD(void, Reset, (), (override));
        MOCK_METHOD(void, SetEnabled, (bool enabled), (override));
        MOCK_METHOD(bool, IsEnabled, (), (const, override));
        MOCK_METHOD(void, SetState, (std::uint8_t x, std::uint8_t y, bool fire), (override));
        MOCK_METHOD(
            Compucolor::Joystick::JoystickState,
            GetState,
            (),
            (const, override)
        );
};
