#include <gtest/gtest.h>

#include "JoystickMouseMapper.h"

using Compucolor::Impl::App::Sfml::JoystickMouseMapper;
using Compucolor::Impl::App::Sfml::LetterboxViewport;
using Compucolor::Impl::App::Sfml::NormalizedLetterboxViewport;

TEST(JoystickMouseMapper, ExactScreenUsesTheCcemuDacRounding) {
    //Arrange
    const auto viewport = LetterboxViewport(384, 256);
    JoystickMouseMapper mapper;

    //Act / Assert
    mapper.SetPointer(0, 0);
    auto state = mapper.Sample(viewport);
    EXPECT_EQ(0, state.x);
    EXPECT_EQ(255, state.y);

    // The reference emulator divides by the canvas width, so the last whole
    // pixel inside a 384px canvas maps to 254/1 rather than 255/0.
    mapper.SetPointer(383, 255);
    state = mapper.Sample(viewport);
    EXPECT_EQ(254, state.x);
    EXPECT_EQ(1, state.y);

    // Coordinates on the far canvas boundary reach the DAC limits.
    mapper.SetPointer(384, 256);
    state = mapper.Sample(viewport);
    EXPECT_EQ(255, state.x);
    EXPECT_EQ(0, state.y);
}

TEST(JoystickMouseMapper, MapsTheCentreToTheMiddleOfBothDacs) {
    //Arrange
    const auto viewport = LetterboxViewport(384, 256);
    JoystickMouseMapper mapper;
    mapper.SetPointer(192, 128);

    //Act
    const auto state = mapper.Sample(viewport);

    //Assert
    EXPECT_EQ(128, state.x);
    EXPECT_EQ(127, state.y);
}

TEST(JoystickMouseMapper, LetterboxBarsAreIgnored) {
    //Arrange: 768x256 window leaves 192 px bars on each side.
    const auto viewport = LetterboxViewport(768, 256);
    JoystickMouseMapper mapper;

    //Act / Assert
    EXPECT_FLOAT_EQ(192.f, viewport.left);
    EXPECT_FLOAT_EQ(384.f, viewport.width);

    mapper.SetPointer(0, 0);
    EXPECT_EQ(0, mapper.Sample(viewport).x);

    mapper.SetPointer(767, 0);
    EXPECT_EQ(255, mapper.Sample(viewport).x);

    mapper.SetPointer(192, 0);
    EXPECT_EQ(0, mapper.Sample(viewport).x);

    mapper.SetPointer(576, 0);
    EXPECT_EQ(255, mapper.Sample(viewport).x);
}

TEST(JoystickMouseMapper, VerticalLetterboxBarsAreIgnored) {
    //Arrange: 384x512 window leaves 128 px bars above and below.
    const auto viewport = LetterboxViewport(384, 512);
    JoystickMouseMapper mapper;

    //Act / Assert
    EXPECT_FLOAT_EQ(128.f, viewport.top);
    EXPECT_FLOAT_EQ(256.f, viewport.height);

    mapper.SetPointer(0, 128);
    EXPECT_EQ(255, mapper.Sample(viewport).y);

    mapper.SetPointer(0, 383);
    EXPECT_EQ(1, mapper.Sample(viewport).y);

    mapper.SetPointer(0, 384);
    EXPECT_EQ(0, mapper.Sample(viewport).y);

    mapper.SetPointer(0, 0);
    EXPECT_EQ(255, mapper.Sample(viewport).y);
}

TEST(JoystickMouseMapper, TracksTheFireButtonAndCanReleaseIt) {
    //Arrange
    JoystickMouseMapper mapper;

    //Act / Assert
    mapper.SetFire(true);
    EXPECT_TRUE(mapper.Sample(LetterboxViewport(384, 256)).fire);

    mapper.ReleaseFire();
    EXPECT_FALSE(mapper.Sample(LetterboxViewport(384, 256)).fire);
}

TEST(JoystickMouseMapper, NormalizedViewportIsInSfmlViewCoordinates) {
    //Act / Assert
    const auto exact = NormalizedLetterboxViewport(384, 256);
    EXPECT_FLOAT_EQ(0.f, exact.left);
    EXPECT_FLOAT_EQ(0.f, exact.top);
    EXPECT_FLOAT_EQ(1.f, exact.width);
    EXPECT_FLOAT_EQ(1.f, exact.height);

    const auto wide = NormalizedLetterboxViewport(768, 256);
    EXPECT_FLOAT_EQ(0.25f, wide.left);
    EXPECT_FLOAT_EQ(0.f, wide.top);
    EXPECT_FLOAT_EQ(0.5f, wide.width);
    EXPECT_FLOAT_EQ(1.f, wide.height);

    const auto tall = NormalizedLetterboxViewport(384, 512);
    EXPECT_FLOAT_EQ(0.f, tall.left);
    EXPECT_FLOAT_EQ(0.25f, tall.top);
    EXPECT_FLOAT_EQ(1.f, tall.width);
    EXPECT_FLOAT_EQ(0.5f, tall.height);

    const auto empty = NormalizedLetterboxViewport(0, 0);
    EXPECT_FLOAT_EQ(0.f, empty.left);
    EXPECT_FLOAT_EQ(0.f, empty.top);
    EXPECT_FLOAT_EQ(1.f, empty.width);
    EXPECT_FLOAT_EQ(1.f, empty.height);
}
