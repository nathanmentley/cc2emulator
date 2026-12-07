#include <memory>
#include <stdexcept>

#include <boost/json.hpp>
#include <gtest/gtest.h>

#include "JoystickEmulator.h"

using Compucolor::Impl::Joystick::JoystickEmulator;

TEST(JoystickEmulator, StartsDisabledWithTheNeutralPosition) {
    //Arrange
    JoystickEmulator joystick;

    //Act
    const auto state = joystick.GetState();

    //Assert
    EXPECT_FALSE(joystick.IsEnabled());
    EXPECT_EQ(0, state.x);
    EXPECT_EQ(255, state.y);
    EXPECT_FALSE(state.fire);
}

TEST(JoystickEmulator, IgnoresStateChangesWhileDisabled) {
    //Arrange
    JoystickEmulator joystick;

    //Act
    joystick.SetState(128, 64, true);
    const auto state = joystick.GetState();

    //Assert
    EXPECT_EQ(0, state.x);
    EXPECT_EQ(255, state.y);
    EXPECT_FALSE(state.fire);
}

TEST(JoystickEmulator, ReportsHostStateOnceEnabled) {
    //Arrange
    JoystickEmulator joystick;

    //Act
    joystick.SetEnabled(true);
    joystick.SetState(0x2A, 0xD5, true);
    const auto state = joystick.GetState();

    //Assert
    EXPECT_TRUE(joystick.IsEnabled());
    EXPECT_EQ(0x2A, state.x);
    EXPECT_EQ(0xD5, state.y);
    EXPECT_TRUE(state.fire);
}

TEST(JoystickEmulator, DisablingReleasesFireButKeepsPosition) {
    //Arrange
    JoystickEmulator joystick;
    joystick.SetEnabled(true);
    joystick.SetState(12, 34, true);

    //Act
    joystick.SetEnabled(false);
    const auto state = joystick.GetState();

    //Assert
    EXPECT_EQ(12, state.x);
    EXPECT_EQ(34, state.y);
    EXPECT_FALSE(state.fire);
}

TEST(JoystickEmulator, ResetRestoresTheNeutralPosition) {
    //Arrange
    JoystickEmulator joystick;
    joystick.SetEnabled(true);
    joystick.SetState(200, 100, true);

    //Act
    joystick.Reset();
    const auto state = joystick.GetState();

    //Assert
    EXPECT_TRUE(joystick.IsEnabled());
    EXPECT_EQ(0, state.x);
    EXPECT_EQ(255, state.y);
    EXPECT_FALSE(state.fire);
}

TEST(JoystickEmulator, SavesAndLoadsState) {
    //Arrange
    JoystickEmulator source;
    source.SetEnabled(true);
    source.SetState(77, 188, true);
    auto saved = source.SaveState();

    JoystickEmulator target;

    //Act
    target.LoadState(std::make_shared<boost::json::value>(*saved));
    const auto state = target.GetState();

    //Assert
    ASSERT_TRUE(saved);
    EXPECT_EQ(77, state.x);
    EXPECT_EQ(188, state.y);
    EXPECT_TRUE(state.fire);
}

TEST(JoystickEmulator, RejectsInvalidState) {
    //Arrange
    JoystickEmulator joystick;
    auto invalid = std::make_shared<boost::json::value>(
        boost::json::object{ { "x", 300 }, { "y", 0 }, { "fire", false } }
    );

    //Act / Assert
    EXPECT_THROW(joystick.LoadState(invalid), std::runtime_error);
    EXPECT_THROW(joystick.LoadState(nullptr), std::runtime_error);
}

TEST(JoystickEmulator, StopReleasesFire) {
    //Arrange
    JoystickEmulator joystick;
    joystick.SetEnabled(true);
    joystick.SetState(1, 2, true);

    //Act
    joystick.Stop();

    //Assert
    EXPECT_FALSE(joystick.GetState().fire);
}
