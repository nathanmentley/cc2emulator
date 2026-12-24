#pragma once

#include <optional>
#include <string>
#include <vector>

#include <gdk/gdk.h>

#include <Compucolor/Keyboard/CompucolorIIKey.h>

namespace Compucolor::Impl::App::Gtk
{
    struct HostKeyOverride {
        guint keyval = 0;
        GdkModifierType modifiers = static_cast<GdkModifierType>(0);
        Compucolor::Keyboard::CompucolorIIKey target{};
        bool targetShift = false;
    };

    // Translates GDK key values into Compucolor II matrix keys. Special keys
    // map directly; digits and punctuation are resolved from the character the
    // PC key produces so that shifted symbols match the original keyboard.
    class KeyboardTranslator {
        public:
            KeyboardTranslator() = default;

            // Direct key mapping; returns nullopt for keys handled only as characters.
            static std::optional<Compucolor::Keyboard::CompucolorIIKey> ConvertKey(
                guint keyval
            );

            // US-layout character for a key: unshifted letters become uppercase,
            // shifted letters lowercase (the CC2 is a typewriter keyboard).
            // Digits and punctuation follow the US shifted symbols; other keys
            // return nullopt.
            static std::optional<char> ToAscii(guint keyval, bool shift);

            // Only these modifiers participate in a user override. Alt remains
            // reserved for emulator hotkeys, and lock state is reflected in keyval.
            static GdkModifierType RelevantModifiers(GdkModifierType state);

            static std::vector<HostKeyOverride> ParseOverrides(
                const std::string& serialized
            );
            static std::string SerializeOverrides(
                const std::vector<HostKeyOverride>& overrides
            );
            static std::string FormatHostKey(const HostKeyOverride& override);
    };
}
