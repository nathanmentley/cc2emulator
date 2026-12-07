#pragma once

#include <array>
#include <cstddef>

namespace Compucolor::Impl::App::Gtk
{
    // Palettes for the eight hardware colours. This X-macro is the single source
    // of truth for theme enum values, combo labels and the theme count.
    // Append new themes only: the saved `theme` setting stores the enum index.
#define CC2_THEMES(X)                       \
    X(Standard,       "Standard")           \
    X(Synthwave,      "Synthwave")          \
    X(Gruvbox,        "Gruvbox")            \
    X(WarmRetro,      "WarmRetro")          \
    X(AmberTerminal,  "Amber Terminal")     \
    X(GreenPhosphor,  "Green Phosphor")     \
    X(Commodore64,    "Commodore 64")       \
    X(Cga,            "CGA")                \
    X(SolarizedDark,  "Solarized Dark")     \
    X(Nord,           "Nord")

    enum class Theme {
#define CC2_THEME_ENUM(name, label) name,
        CC2_THEMES(CC2_THEME_ENUM)
#undef CC2_THEME_ENUM
    };

    inline constexpr auto ThemeNames = std::to_array<const char*>({
#define CC2_THEME_LABEL(name, label) label,
        CC2_THEMES(CC2_THEME_LABEL)
#undef CC2_THEME_LABEL
    });

#undef CC2_THEMES

    [[nodiscard]] constexpr std::size_t ThemeCount() noexcept
    {
        return ThemeNames.size();
    }

    [[nodiscard]] constexpr const char* ToString(const Theme theme) noexcept
    {
        const auto index = static_cast<std::size_t>(theme);

        return index < ThemeCount() ? ThemeNames[index] : "Unknown";
    }

    // Converts a persisted index to a Theme, falling back to Standard for
    // missing or out-of-range values.
    [[nodiscard]] constexpr Theme ThemeFromInt(const int value) noexcept
    {
        if (value < 0 || value >= static_cast<int>(ThemeCount()))
        {
            return Theme::Standard;
        }

        return static_cast<Theme>(value);
    }
}
