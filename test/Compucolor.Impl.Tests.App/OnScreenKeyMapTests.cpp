#include <set>
#include <string_view>

#include <gtest/gtest.h>

#include "AsciiKeyMap.h"
#include "OnScreenKeyMap.h"

using Compucolor::Keyboard::CompucolorIIKey;

using Compucolor::Impl::App::Sfml::AsciiKeyMap;
using Compucolor::Impl::App::Sfml::IsLatchedOnScreenModifier;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardModel;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardModelName;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardSize;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardSizeName;
using Compucolor::Impl::App::Sfml::OnScreenKeyRows;
using Compucolor::Impl::App::Sfml::ParseOnScreenKeyboardModel;
using Compucolor::Impl::App::Sfml::ParseOnScreenKeyboardSize;

namespace
{
    std::set<CompucolorIIKey> AllOnScreenKeys(
        const OnScreenKeyboardModel model = OnScreenKeyboardModel::Deluxe
    )
    {
        std::set<CompucolorIIKey> keys;

        for (const auto& row : OnScreenKeyRows(model))
        {
            for (const auto& key : row.keys)
            {
                keys.insert(key.key);
            }
        }

        return keys;
    }
}

TEST(OnScreenKeyMap, RowsHaveLabelsAndKeys) {
    //Arrange
    const auto& rows = OnScreenKeyRows();

    //Act / Assert
    ASSERT_FALSE(rows.empty());

    for (const auto& row : rows)
    {
        EXPECT_NE(row.title, nullptr);
        ASSERT_NE(row.title, std::string_view{});
        EXPECT_FALSE(row.keys.empty()) << row.title;

        for (const auto& key : row.keys)
        {
            ASSERT_NE(key.label, nullptr) << row.title;
            EXPECT_NE(key.label, std::string_view{}) << row.title;
        }
    }
}

TEST(OnScreenKeyMap, EveryCompucolorKeyAppearsExactlyOnce) {
    //Arrange
    const auto keys = AllOnScreenKeys();
    const auto last = static_cast<int>(CompucolorIIKey::NumPeriod);

    //Act / Assert
    for (int value = 0; value <= last; ++value)
    {
        EXPECT_TRUE(keys.contains(static_cast<CompucolorIIKey>(value))) << value;
    }

    std::size_t count = 0;

    for (const auto& row : OnScreenKeyRows())
    {
        count += row.keys.size();
    }

    EXPECT_EQ(count, keys.size());
    EXPECT_EQ(count, static_cast<std::size_t>(last) + 1);
}

TEST(OnScreenKeyMap, EveryPrintableAsciiKeyHasAButton) {
    //Arrange
    const auto keys = AllOnScreenKeys();

    //Act / Assert
    for (char character = ' '; character <= '~'; ++character)
    {
        const auto chord = AsciiKeyMap::Lookup(character);

        if (!chord.has_value())
        {
            continue;
        }

        EXPECT_TRUE(keys.contains(chord->key)) << character;
    }
}

TEST(OnScreenKeyMap, BasicModelHidesEnhancedAndDeluxeKeys) {
    //Arrange
    const auto basic = AllOnScreenKeys(OnScreenKeyboardModel::Basic);

    //Act / Assert
    EXPECT_TRUE(basic.contains(CompucolorIIKey::A));
    EXPECT_TRUE(basic.contains(CompucolorIIKey::Space));
    EXPECT_TRUE(basic.contains(CompucolorIIKey::Break));
    EXPECT_FALSE(basic.contains(CompucolorIIKey::F0));
    EXPECT_FALSE(basic.contains(CompucolorIIKey::F15));
    EXPECT_FALSE(basic.contains(CompucolorIIKey::Red));
    EXPECT_FALSE(basic.contains(CompucolorIIKey::Num0));
    EXPECT_FALSE(basic.contains(CompucolorIIKey::Delchar));
    EXPECT_FALSE(basic.contains(CompucolorIIKey::Insert));
}

TEST(OnScreenKeyMap, EnhancedModelAddsAddOnKeysButNotFunctionKeys) {
    //Arrange
    const auto basic = AllOnScreenKeys(OnScreenKeyboardModel::Basic);
    const auto enhanced = AllOnScreenKeys(OnScreenKeyboardModel::Enhanced);

    //Act / Assert
    EXPECT_TRUE(enhanced.contains(CompucolorIIKey::Red));
    EXPECT_TRUE(enhanced.contains(CompucolorIIKey::Num0));
    EXPECT_TRUE(enhanced.contains(CompucolorIIKey::Delchar));
    EXPECT_TRUE(enhanced.contains(CompucolorIIKey::Insert));
    EXPECT_FALSE(enhanced.contains(CompucolorIIKey::F0));

    for (const auto key : basic)
    {
        EXPECT_TRUE(enhanced.contains(key));
    }
}

TEST(OnScreenKeyMap, DeluxeModelIncludesEveryKey) {
    //Arrange
    const auto deluxe = AllOnScreenKeys(OnScreenKeyboardModel::Deluxe);

    //Act / Assert
    EXPECT_TRUE(deluxe.contains(CompucolorIIKey::F0));
    EXPECT_TRUE(deluxe.contains(CompucolorIIKey::F15));
    EXPECT_EQ(deluxe, AllOnScreenKeys());
}

TEST(OnScreenKeyMap, ModelNamesRoundTrip) {
    //Act / Assert
    EXPECT_EQ(OnScreenKeyboardModel::Basic, ParseOnScreenKeyboardModel("basic"));
    EXPECT_EQ(OnScreenKeyboardModel::Enhanced, ParseOnScreenKeyboardModel("enhanced"));
    EXPECT_EQ(OnScreenKeyboardModel::Deluxe, ParseOnScreenKeyboardModel("deluxe"));
    EXPECT_EQ(OnScreenKeyboardModel::Deluxe, ParseOnScreenKeyboardModel("unknown"));

    for (const auto model : {
        OnScreenKeyboardModel::Basic,
        OnScreenKeyboardModel::Enhanced,
        OnScreenKeyboardModel::Deluxe
    })
    {
        EXPECT_EQ(model, ParseOnScreenKeyboardModel(OnScreenKeyboardModelName(model)));
    }
}

TEST(OnScreenKeyMap, SizeNamesRoundTrip) {
    //Act / Assert
    EXPECT_EQ(OnScreenKeyboardSize::Small, ParseOnScreenKeyboardSize("small"));
    EXPECT_EQ(OnScreenKeyboardSize::Medium, ParseOnScreenKeyboardSize("medium"));
    EXPECT_EQ(OnScreenKeyboardSize::Large, ParseOnScreenKeyboardSize("large"));
    EXPECT_EQ(OnScreenKeyboardSize::Medium, ParseOnScreenKeyboardSize("unknown"));

    for (const auto size : {
        OnScreenKeyboardSize::Small,
        OnScreenKeyboardSize::Medium,
        OnScreenKeyboardSize::Large
    })
    {
        EXPECT_EQ(size, ParseOnScreenKeyboardSize(OnScreenKeyboardSizeName(size)));
    }
}

TEST(OnScreenKeyMap, ModifiersAreLatched) {
    //Act / Assert
    EXPECT_TRUE(IsLatchedOnScreenModifier(CompucolorIIKey::Shift));
    EXPECT_TRUE(IsLatchedOnScreenModifier(CompucolorIIKey::Ctrl));
    EXPECT_TRUE(IsLatchedOnScreenModifier(CompucolorIIKey::Capslock));
    EXPECT_TRUE(IsLatchedOnScreenModifier(CompucolorIIKey::Repeat));
    EXPECT_FALSE(IsLatchedOnScreenModifier(CompucolorIIKey::Auto));
    EXPECT_FALSE(IsLatchedOnScreenModifier(CompucolorIIKey::A));
}
