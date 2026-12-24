#include <set>
#include <string>

#include <gtest/gtest.h>

#include "Hotkeys.h"

using Compucolor::Impl::App::Gtk::HotkeyAction;
using Compucolor::Impl::App::Gtk::HotkeyDefinitions;
using Compucolor::Impl::App::Gtk::IsAltKey;
using Compucolor::Impl::App::Gtk::MatchHotkey;
using Compucolor::Impl::App::Gtk::ScaleHotkey;
using Compucolor::Impl::App::Gtk::Shortcut;

namespace
{
    std::string Chord(const guint key, const bool shift)
    {
        return (shift ? "Shift+" : "") + std::to_string(static_cast<int>(key));
    }
}

TEST(Hotkeys, ChordsAreUnique) {
    //Arrange
    std::set<std::string> chords;

    //Act / Assert
    for (const auto& definition : HotkeyDefinitions)
    {
        const std::string chord = Chord(definition.keyval, definition.shift);
        EXPECT_TRUE(chords.insert(chord).second) << "Duplicate chord: " << chord;
    }
}

TEST(Hotkeys, EveryActionHasShortcutAndDescription) {
    //Act / Assert
    for (const auto& definition : HotkeyDefinitions)
    {
        EXPECT_NE(std::string(Shortcut(definition.action)), "") << static_cast<int>(definition.action);
        EXPECT_NE(std::string(definition.description), "") << Shortcut(definition.action);
    }
}

TEST(Hotkeys, MatchRequiresExactShiftState) {
    //Act / Assert
    EXPECT_EQ(MatchHotkey(GDK_KEY_s, false), HotkeyAction::SmoothScaling);
    EXPECT_EQ(MatchHotkey(GDK_KEY_s, true), HotkeyAction::SaveState);
    EXPECT_EQ(MatchHotkey(GDK_KEY_q, false), std::nullopt);
    EXPECT_EQ(MatchHotkey(GDK_KEY_q, true), HotkeyAction::Quit);
    EXPECT_EQ(MatchHotkey(GDK_KEY_j, false), HotkeyAction::Joystick);
}

TEST(Hotkeys, AltKeysAreRecognizedAsTheHostModifier) {
    //Act / Assert
    EXPECT_TRUE(IsAltKey(GDK_KEY_Alt_L));
    EXPECT_TRUE(IsAltKey(GDK_KEY_Alt_R));
    EXPECT_FALSE(IsAltKey(GDK_KEY_Control_L));
}

TEST(Hotkeys, ScaleActionsAreContiguous) {
    //Act / Assert
    EXPECT_EQ(ScaleHotkey(1), HotkeyAction::Scale1);
    EXPECT_EQ(ScaleHotkey(4), HotkeyAction::Scale4);
    EXPECT_EQ(std::string(Shortcut(ScaleHotkey(3))), "Alt+3");
}
