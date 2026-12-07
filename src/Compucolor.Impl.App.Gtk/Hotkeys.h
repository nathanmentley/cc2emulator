#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include <gdk/gdk.h>

namespace Compucolor::Impl::App::Gtk
{
    // Host-only shortcuts. Alt is never forwarded to the emulated keyboard, so
    // every Alt chord is safe to use for the UI without disturbing Compucolor
    // software. Scale actions are kept contiguous for ScaleHotkey().
    enum class HotkeyAction {
        Fullscreen,
        Scale1,
        Scale2,
        Scale3,
        Scale4,
        SmoothScaling,
        CrtEffects,
        Sound,
        ToggleMenu,
        Screenshot,
        SaveState,
        LoadState,
        ToggleReplayRecording,
        Pause,
        RealSpeed,
        DiskPanel,
        OnScreenKeyboard,
        Joystick,
        TraceRecording,
        ClearTraces,
        CpuDebug,
        Preferences,
        KeyboardHelp,
        About,
        Quit
    };

    struct HotkeyDefinition {
        HotkeyAction action;
        guint keyval;
        bool shift;
        const char* shortcut;
        const char* description;
    };

    inline constexpr auto HotkeyDefinitions = std::to_array<HotkeyDefinition>({
        {HotkeyAction::Fullscreen,           GDK_KEY_Return, false, "Alt+Enter",    "Toggle fullscreen"},
        {HotkeyAction::Scale1,               GDK_KEY_1,      false, "Alt+1",        "Window scale 1x"},
        {HotkeyAction::Scale2,               GDK_KEY_2,      false, "Alt+2",        "Window scale 2x"},
        {HotkeyAction::Scale3,               GDK_KEY_3,      false, "Alt+3",        "Window scale 3x"},
        {HotkeyAction::Scale4,               GDK_KEY_4,      false, "Alt+4",        "Window scale 4x"},
        {HotkeyAction::SmoothScaling,        GDK_KEY_s,      false, "Alt+S",        "Toggle smooth scaling"},
        {HotkeyAction::CrtEffects,           GDK_KEY_f,      true,  "Alt+Shift+F",  "Toggle CRT effects"},
        {HotkeyAction::Sound,                GDK_KEY_a,      false, "Alt+A",        "Toggle sound"},
        {HotkeyAction::ToggleMenu,           GDK_KEY_m,      false, "Alt+M",        "Show or hide the menu"},
        {HotkeyAction::Screenshot,           GDK_KEY_p,      false, "Alt+P",        "Save a screenshot"},
        {HotkeyAction::SaveState,            GDK_KEY_s,      true,  "Alt+Shift+S",  "Save emulator state"},
        {HotkeyAction::LoadState,            GDK_KEY_l,      true,  "Alt+Shift+L",  "Load emulator state"},
        {HotkeyAction::ToggleReplayRecording,GDK_KEY_r,      false, "Alt+R",        "Start or stop replay recording"},
        {HotkeyAction::Pause,                GDK_KEY_p,      true,  "Alt+Shift+P",  "Pause or resume"},
        {HotkeyAction::RealSpeed,            GDK_KEY_r,      true,  "Alt+Shift+R",  "Toggle real speed"},
        {HotkeyAction::DiskPanel,            GDK_KEY_d,      false, "Alt+D",        "Toggle the disk panel"},
        {HotkeyAction::OnScreenKeyboard,     GDK_KEY_k,      false, "Alt+K",        "Show or hide the on-screen keyboard"},
        {HotkeyAction::Joystick,             GDK_KEY_j,      false, "Alt+J",        "Toggle joystick emulation"},
        {HotkeyAction::TraceRecording,       GDK_KEY_t,      false, "Alt+T",        "Toggle trace recording"},
        {HotkeyAction::ClearTraces,          GDK_KEY_t,      true,  "Alt+Shift+T",  "Clear traces"},
        {HotkeyAction::CpuDebug,             GDK_KEY_c,      false, "Alt+C",        "Toggle the CPU debug window"},
        {HotkeyAction::Preferences,          GDK_KEY_o,      false, "Alt+O",        "Open preferences"},
        {HotkeyAction::KeyboardHelp,         GDK_KEY_h,      false, "Alt+H",        "Show keyboard help"},
        {HotkeyAction::About,                GDK_KEY_i,      false, "Alt+I",        "Show about"},
        {HotkeyAction::Quit,                 GDK_KEY_q,      true,  "Alt+Shift+Q",  "Quit the emulator"}
    });

    [[nodiscard]] constexpr const char* Shortcut(const HotkeyAction action) noexcept
    {
        for (const HotkeyDefinition& definition : HotkeyDefinitions)
        {
            if (definition.action == action)
            {
                return definition.shortcut;
            }
        }

        return "";
    }

    [[nodiscard]] constexpr const char* HotkeyDescription(const HotkeyAction action) noexcept
    {
        for (const HotkeyDefinition& definition : HotkeyDefinitions)
        {
            if (definition.action == action)
            {
                return definition.description;
            }
        }

        return "";
    }

    [[nodiscard]] inline std::optional<HotkeyAction> MatchHotkey(
        const guint keyval,
        const bool shift
    ) noexcept
    {
        const guint normalized = gdk_keyval_to_lower(keyval);

        for (const HotkeyDefinition& definition : HotkeyDefinitions)
        {
            if (definition.keyval == normalized && definition.shift == shift)
            {
                return definition.action;
            }
        }

        return std::nullopt;
    }

    [[nodiscard]] constexpr bool IsAltKey(const guint keyval) noexcept
    {
        return keyval == GDK_KEY_Alt_L || keyval == GDK_KEY_Alt_R;
    }

    [[nodiscard]] constexpr HotkeyAction ScaleHotkey(const int option) noexcept
    {
        return static_cast<HotkeyAction>(
            static_cast<int>(HotkeyAction::Scale1) + (option - 1)
        );
    }
}
