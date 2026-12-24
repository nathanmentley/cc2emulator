#include "KeyboardTranslator.h"

#include <algorithm>
#include <exception>
#include <sstream>
#include <string>

#include <Compucolor/App/Replay/ReplayKeyNames.h>

namespace
{
    using Compucolor::Impl::App::Replay::ReplayKeyNames;

    // Map a shifted punctuation key value back to the unshifted key on the same
    // physical key. This mirrors the US layout used by the SFML host.
    guint BaseKeyval(const guint keyval)
    {
        switch (keyval)
        {
            case GDK_KEY_exclam:      return GDK_KEY_1;
            case GDK_KEY_at:          return GDK_KEY_2;
            case GDK_KEY_numbersign:  return GDK_KEY_3;
            case GDK_KEY_dollar:      return GDK_KEY_4;
            case GDK_KEY_percent:     return GDK_KEY_5;
            case GDK_KEY_asciicircum: return GDK_KEY_6;
            case GDK_KEY_ampersand:   return GDK_KEY_7;
            case GDK_KEY_asterisk:    return GDK_KEY_8;
            case GDK_KEY_parenleft:   return GDK_KEY_9;
            case GDK_KEY_parenright:  return GDK_KEY_0;

            case GDK_KEY_underscore:  return GDK_KEY_minus;
            case GDK_KEY_plus:        return GDK_KEY_equal;
            case GDK_KEY_braceleft:   return GDK_KEY_bracketleft;
            case GDK_KEY_braceright:  return GDK_KEY_bracketright;
            case GDK_KEY_bar:         return GDK_KEY_backslash;
            case GDK_KEY_colon:       return GDK_KEY_semicolon;
            case GDK_KEY_quotedbl:    return GDK_KEY_apostrophe;
            case GDK_KEY_less:        return GDK_KEY_comma;
            case GDK_KEY_greater:     return GDK_KEY_period;
            case GDK_KEY_question:    return GDK_KEY_slash;
            case GDK_KEY_asciitilde:  return GDK_KEY_grave;

            default:
                return keyval;
        }
    }

    bool DigitFor(const guint keyval, int& digit)
    {
        const guint base = BaseKeyval(keyval);

        if (base >= GDK_KEY_0 && base <= GDK_KEY_9)
        {
            digit = static_cast<int>(base - GDK_KEY_0);

            return true;
        }

        return false;
    }
}

std::optional<Compucolor::Keyboard::CompucolorIIKey>
Compucolor::Impl::App::Gtk::KeyboardTranslator::ConvertKey(const guint keyval)
{
    const guint lower = gdk_keyval_to_lower(keyval);

    if (lower >= GDK_KEY_a && lower <= GDK_KEY_z)
    {
        return static_cast<Compucolor::Keyboard::CompucolorIIKey>(
            static_cast<int>(Compucolor::Keyboard::CompucolorIIKey::A) +
            static_cast<int>(lower - GDK_KEY_a)
        );
    }

    if (lower >= GDK_KEY_0 && lower <= GDK_KEY_9)
    {
        return static_cast<Compucolor::Keyboard::CompucolorIIKey>(
            static_cast<int>(Compucolor::Keyboard::CompucolorIIKey::Zero) +
            static_cast<int>(lower - GDK_KEY_0)
        );
    }

    switch (lower)
    {
        case GDK_KEY_KP_0:
            return Compucolor::Keyboard::CompucolorIIKey::Num0;
        case GDK_KEY_KP_1:
            return Compucolor::Keyboard::CompucolorIIKey::Num1;
        case GDK_KEY_KP_2:
            return Compucolor::Keyboard::CompucolorIIKey::Num2;
        case GDK_KEY_KP_3:
            return Compucolor::Keyboard::CompucolorIIKey::Num3;
        case GDK_KEY_KP_4:
            return Compucolor::Keyboard::CompucolorIIKey::Num4;
        case GDK_KEY_KP_5:
            return Compucolor::Keyboard::CompucolorIIKey::Num5;
        case GDK_KEY_KP_6:
            return Compucolor::Keyboard::CompucolorIIKey::Num6;
        case GDK_KEY_KP_7:
            return Compucolor::Keyboard::CompucolorIIKey::Num7;
        case GDK_KEY_KP_8:
            return Compucolor::Keyboard::CompucolorIIKey::Num8;
        case GDK_KEY_KP_9:
            return Compucolor::Keyboard::CompucolorIIKey::Num9;

        case GDK_KEY_F1:
            return Compucolor::Keyboard::CompucolorIIKey::F1;
        case GDK_KEY_F2:
            return Compucolor::Keyboard::CompucolorIIKey::F2;
        case GDK_KEY_F3:
            return Compucolor::Keyboard::CompucolorIIKey::F3;
        case GDK_KEY_F4:
            return Compucolor::Keyboard::CompucolorIIKey::F4;
        case GDK_KEY_F5:
            return Compucolor::Keyboard::CompucolorIIKey::F5;
        case GDK_KEY_F6:
            return Compucolor::Keyboard::CompucolorIIKey::F6;
        case GDK_KEY_F7:
            return Compucolor::Keyboard::CompucolorIIKey::F7;
        case GDK_KEY_F8:
            return Compucolor::Keyboard::CompucolorIIKey::F8;
        case GDK_KEY_F9:
            return Compucolor::Keyboard::CompucolorIIKey::F9;
        case GDK_KEY_F10:
            return Compucolor::Keyboard::CompucolorIIKey::F10;
        case GDK_KEY_F11:
            return Compucolor::Keyboard::CompucolorIIKey::F11;
        case GDK_KEY_F12:
            return Compucolor::Keyboard::CompucolorIIKey::F12;
        case GDK_KEY_F13:
            return Compucolor::Keyboard::CompucolorIIKey::F13;
        case GDK_KEY_F14:
            return Compucolor::Keyboard::CompucolorIIKey::F14;
        case GDK_KEY_F15:
            return Compucolor::Keyboard::CompucolorIIKey::F15;

        case GDK_KEY_Escape:
            return Compucolor::Keyboard::CompucolorIIKey::Esc;
        case GDK_KEY_Control_L:
        case GDK_KEY_Control_R:
            return Compucolor::Keyboard::CompucolorIIKey::Ctrl;
        case GDK_KEY_Shift_L:
        case GDK_KEY_Shift_R:
            return Compucolor::Keyboard::CompucolorIIKey::Shift;
        // Alt is reserved for host shortcuts and never reaches this translator.
        case GDK_KEY_Super_L:
            return Compucolor::Keyboard::CompucolorIIKey::Auto;
        case GDK_KEY_Super_R:
            return Compucolor::Keyboard::CompucolorIIKey::Repeat;
        case GDK_KEY_space:
            return Compucolor::Keyboard::CompucolorIIKey::Space;
        case GDK_KEY_BackSpace:
            return Compucolor::Keyboard::CompucolorIIKey::Bksp;
        case GDK_KEY_Return:
        case GDK_KEY_KP_Enter:
            return Compucolor::Keyboard::CompucolorIIKey::Cr;
        case GDK_KEY_Left:
            return Compucolor::Keyboard::CompucolorIIKey::Curlft;
        case GDK_KEY_Right:
            return Compucolor::Keyboard::CompucolorIIKey::Currgt;
        case GDK_KEY_Up:
            return Compucolor::Keyboard::CompucolorIIKey::CurUp;
        case GDK_KEY_Down:
            return Compucolor::Keyboard::CompucolorIIKey::CurDwn;
        case GDK_KEY_Home:
            return Compucolor::Keyboard::CompucolorIIKey::Home;
        case GDK_KEY_Tab:
            return Compucolor::Keyboard::CompucolorIIKey::Tab;
        case GDK_KEY_Insert:
            return Compucolor::Keyboard::CompucolorIIKey::Inschar;
        case GDK_KEY_Delete:
            return Compucolor::Keyboard::CompucolorIIKey::Delchar;
        case GDK_KEY_Page_Up:
            return Compucolor::Keyboard::CompucolorIIKey::EPage;
        case GDK_KEY_Page_Down:
            return Compucolor::Keyboard::CompucolorIIKey::ELine;
        case GDK_KEY_End:
            return Compucolor::Keyboard::CompucolorIIKey::Home;
        case GDK_KEY_Pause:
            return Compucolor::Keyboard::CompucolorIIKey::Break;

        default:
            return {};
    }
}

std::optional<char> Compucolor::Impl::App::Gtk::KeyboardTranslator::ToAscii(
    const guint keyval,
    const bool shift
)
{
    const guint lower = gdk_keyval_to_lower(keyval);

    if (lower >= GDK_KEY_a && lower <= GDK_KEY_z)
    {
        const int offset = static_cast<int>(lower - GDK_KEY_a);
        const bool producedUpper = keyval >= GDK_KEY_A && keyval <= GDK_KEY_Z;
        const bool producedLower = keyval >= GDK_KEY_a && keyval <= GDK_KEY_z;
        const bool pcShifted = producedUpper || (!producedLower && shift);

        // Inverted for the CC2 typewriter layout: unshifted PC keys produce
        // uppercase letters (no Caps Lock needed), shifted PC keys produce
        // lowercase letters.
        return static_cast<char>((pcShifted ? 'a' : 'A') + offset);
    }

    int digit = 0;

    if (DigitFor(keyval, digit))
    {
        // US layout: shifted digit row.
        static constexpr char shifted[] = {')', '!', '@', '#', '$', '%', '^', '&', '*', '('};

        return shift ? shifted[digit] : static_cast<char>('0' + digit);
    }

    switch (BaseKeyval(keyval))
    {
        case GDK_KEY_minus:      return shift ? '_' : '-';
        case GDK_KEY_equal:      return shift ? '+' : '=';
        case GDK_KEY_bracketleft:return shift ? '{' : '[';
        case GDK_KEY_bracketright:return shift ? '}' : ']';
        case GDK_KEY_backslash:  return shift ? '|' : '\\';
        case GDK_KEY_semicolon:  return shift ? ':' : ';';
        case GDK_KEY_apostrophe: return shift ? '"' : '\'';
        case GDK_KEY_comma:      return shift ? '<' : ',';
        case GDK_KEY_period:     return shift ? '>' : '.';
        case GDK_KEY_slash:      return shift ? '?' : '/';
        case GDK_KEY_grave:      return shift ? '~' : '`';
        default:                 return std::nullopt;
    }
}

GdkModifierType
Compucolor::Impl::App::Gtk::KeyboardTranslator::RelevantModifiers(
    const GdkModifierType state
)
{
    return static_cast<GdkModifierType>(
        state & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_SUPER_MASK)
    );
}

std::vector<Compucolor::Impl::App::Gtk::HostKeyOverride>
Compucolor::Impl::App::Gtk::KeyboardTranslator::ParseOverrides(
    const std::string& serialized
)
{
    std::vector<HostKeyOverride> result;
    std::istringstream records(serialized);
    std::string record;

    while (std::getline(records, record, ';'))
    {
        std::istringstream fields(record);
        std::string keyvalText;
        std::string modifiersText;
        std::string targetText;
        std::string shiftText;

        if (!std::getline(fields, keyvalText, ',') ||
            !std::getline(fields, modifiersText, ',') ||
            !std::getline(fields, targetText, ',') ||
            !std::getline(fields, shiftText, ','))
        {
            continue;
        }

        try
        {
            const unsigned long keyval = std::stoul(keyvalText);
            const unsigned long modifiers = std::stoul(modifiersText);
            const auto target = ReplayKeyNames::FromString(targetText);

            if (keyval == 0 || keyval > G_MAXUINT || !target ||
                (shiftText != "0" && shiftText != "1"))
            {
                continue;
            }

            HostKeyOverride binding{
                static_cast<guint>(keyval),
                RelevantModifiers(static_cast<GdkModifierType>(modifiers)),
                target.value(),
                shiftText == "1"
            };

            const auto existing = std::find_if(
                result.begin(),
                result.end(),
                [&binding](const HostKeyOverride& candidate) {
                    return candidate.keyval == binding.keyval &&
                        candidate.modifiers == binding.modifiers;
                }
            );

            if (existing == result.end())
            {
                result.push_back(binding);
            }
            else
            {
                *existing = binding;
            }
        }
        catch (const std::exception&)
        {
            // Ignore malformed hand-edited entries and retain valid overrides.
        }
    }

    return result;
}

std::string
Compucolor::Impl::App::Gtk::KeyboardTranslator::SerializeOverrides(
    const std::vector<HostKeyOverride>& overrides
)
{
    std::ostringstream serialized;

    for (const HostKeyOverride& binding : overrides)
    {
        serialized
            << binding.keyval << ','
            << static_cast<unsigned int>(RelevantModifiers(binding.modifiers)) << ','
            << ReplayKeyNames::ToString(binding.target) << ','
            << (binding.targetShift ? '1' : '0') << ';';
    }

    return serialized.str();
}

std::string
Compucolor::Impl::App::Gtk::KeyboardTranslator::FormatHostKey(
    const HostKeyOverride& binding
)
{
    std::string label;

    if (binding.modifiers & GDK_CONTROL_MASK)
        label += "Ctrl+";
    if (binding.modifiers & GDK_SHIFT_MASK)
        label += "Shift+";
    if (binding.modifiers & GDK_SUPER_MASK)
        label += "Super+";

    const char* name = gdk_keyval_name(binding.keyval);
    label += name != nullptr ? name : "Unknown";
    return label;
}
