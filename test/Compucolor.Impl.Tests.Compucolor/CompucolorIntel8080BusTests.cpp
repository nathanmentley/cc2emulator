#include <array>
#include <memory>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "CompucolorIntel8080Bus.h"

#include <Compucolor.Tests.Core/MockDebugSink.h>
#include <Compucolor.Tests.Core/MockJoystickEmulator.h>

using Compucolor::Joystick::JoystickState;

using ::testing::NiceMock;
using ::testing::Return;
using ::testing::Truly;

TEST(CompucolorIntel8080Bus, ReadsCrtTimingProm)
{
    constexpr std::array<uint8_t, 7> expected = {
        0x5C, 0x79, 0x3B, 0x9F, 0x06, 0x0C, 0x1F
    };
    Compucolor::Impl::CompucolorII::CompucolorIntel8080Bus bus(nullptr, nullptr);

    for (uint8_t address = 0; address < expected.size(); ++address)
    {
        EXPECT_EQ(expected[address], bus.Read(static_cast<uint8_t>(0x80 + address)));
    }
}

TEST(CompucolorIntel8080Bus, ReadsJoystickPortsWhenTheAddOnIsEnabled)
{
    auto joystick = std::make_shared<NiceMock<MockJoystickEmulator>>();
    ON_CALL(*joystick, IsEnabled()).WillByDefault(Return(true));
    ON_CALL(*joystick, GetState()).WillByDefault(Return(JoystickState{0x34, 0x78, false}));

    Compucolor::Impl::CompucolorII::CompucolorIntel8080Bus bus(nullptr, nullptr, joystick);

    EXPECT_EQ(0x34, bus.Read(0x20));
    EXPECT_EQ(0x34, bus.Read(0xA0));
    EXPECT_EQ(0x78, bus.Read(0x21));
    EXPECT_EQ(0x78, bus.Read(0xA1));
    EXPECT_EQ(0x88, bus.Read(0x30));
    EXPECT_EQ(0x88, bus.Read(0xB0));
}

TEST(CompucolorIntel8080Bus, JoystickStatusReportsFireAsActiveLow)
{
    auto joystick = std::make_shared<NiceMock<MockJoystickEmulator>>();
    ON_CALL(*joystick, IsEnabled()).WillByDefault(Return(true));
    ON_CALL(*joystick, GetState()).WillByDefault(Return(JoystickState{0, 255, true}));

    Compucolor::Impl::CompucolorII::CompucolorIntel8080Bus bus(nullptr, nullptr, joystick);

    EXPECT_EQ(0x80, bus.Read(0x30));
    EXPECT_EQ(0x80, bus.Read(0xB0));
}

TEST(CompucolorIntel8080Bus, JoystickPortsStayUnmappedWhenDisabled)
{
    auto joystick = std::make_shared<NiceMock<MockJoystickEmulator>>();
    ON_CALL(*joystick, IsEnabled()).WillByDefault(Return(false));

    Compucolor::Impl::CompucolorII::CompucolorIntel8080Bus bus(nullptr, nullptr, joystick);

    EXPECT_EQ(0x20, bus.Read(0x20));
    EXPECT_EQ(0x30, bus.Read(0x30));
}

TEST(CompucolorIntel8080Bus, RecordsPortAccessesWhenEnabled)
{
    auto sink = std::make_shared<NiceMock<MockDebugSink>>();
    ON_CALL(*sink, IsEnabled()).WillByDefault(Return(true));
    ON_CALL(*sink, GetCurrentPc()).WillByDefault(Return(0x1234));

    EXPECT_CALL(
        *sink,
        OnPort(Truly([](const Compucolor::Debug::PortEvent& event) {
            return !event.isWrite &&
                event.pc == 0x1234 &&
                event.port == 0x42 &&
                event.value == 0x42;
        }))
    ).Times(1);

    Compucolor::Impl::CompucolorII::CompucolorIntel8080Bus bus(nullptr, nullptr);
    bus.SetDebugSink(sink);

    EXPECT_EQ(0x42, bus.Read(0x42));
}
