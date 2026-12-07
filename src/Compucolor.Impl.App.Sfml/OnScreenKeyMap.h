#pragma once

#include <string>
#include <vector>

#include <Compucolor/Keyboard/CompucolorIIKey.h>

namespace Compucolor::Impl::App::Sfml
{
    // Keyboard models mirror the basic/enhanced/deluxe physical CC2 keyboards.
    // A more capable layout includes every key from the simpler layouts.
    enum class OnScreenKeyboardModel {
        Basic = 1,
        Enhanced = 2,
        Deluxe = 3
    };

    enum class OnScreenKeyboardSize {
        Small,
        Medium,
        Large
    };

    // A clickable key in the on-screen keyboard panel. Labels show the
    // unshifted and shifted characters where the CC2 prints both.
    struct OnScreenKey {
        const char* label;
        Compucolor::Keyboard::CompucolorIIKey key;
    };

    struct OnScreenKeyRow {
        const char* title;
        std::vector<OnScreenKey> keys;
    };

    // Grouped layout covering the full Compucolor II key enum. Sorted by
    // function rather than by physical key so the panel stays readable.
    // Deluxe (the default) includes every key; simpler models hide keys that
    // were not fitted to that physical keyboard.
    [[nodiscard]] const std::vector<OnScreenKeyRow>& OnScreenKeyRows(
        OnScreenKeyboardModel model = OnScreenKeyboardModel::Deluxe
    );

    // Settings helpers. Unknown strings fall back to deluxe/medium so a stale
    // or hand-edited settings file cannot hide the panel.
    [[nodiscard]] OnScreenKeyboardModel ParseOnScreenKeyboardModel(
        const std::string& value
    ) noexcept;

    [[nodiscard]] const char* OnScreenKeyboardModelName(
        OnScreenKeyboardModel model
    ) noexcept;

    [[nodiscard]] OnScreenKeyboardSize ParseOnScreenKeyboardSize(
        const std::string& value
    ) noexcept;

    [[nodiscard]] const char* OnScreenKeyboardSizeName(
        OnScreenKeyboardSize size
    ) noexcept;

    // These row-16 keys are held until the user clicks them again, so a
    // following key click is sampled with the modifier active.
    [[nodiscard]] bool IsLatchedOnScreenModifier(
        Compucolor::Keyboard::CompucolorIIKey key
    ) noexcept;
}
