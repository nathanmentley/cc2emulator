#include "Display.h"

#include <algorithm>
#include <cstring>

#include <Compucolor/App/CrtEffects.h>
#include <Compucolor/App/JoystickMouseMapper.h>

using Compucolor::Common::Color;

using Compucolor::Impl::App::ApplyCrtEffects;
using Compucolor::Impl::App::BuildCrtVignetteMask;
using Compucolor::Impl::App::CrtEffectSettings;
using Compucolor::Impl::App::Gtk::Display;
using Compucolor::Impl::App::Gtk::Theme;

Display::Display()
{
    _widget = gtk_drawing_area_new();
    gtk_widget_set_hexpand(_widget, TRUE);
    gtk_widget_set_vexpand(_widget, TRUE);
    gtk_widget_set_focusable(_widget, TRUE);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(_widget), static_cast<int>(Width));
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(_widget), static_cast<int>(Height));
    gtk_drawing_area_set_draw_func(
        GTK_DRAWING_AREA(_widget),
        OnDraw,
        this,
        nullptr
    );
    g_signal_connect(_widget, "destroy", G_CALLBACK(OnWidgetDestroyed), this);

    for (std::size_t alphaIndex = 3; alphaIndex < FrameSize; alphaIndex += 4)
    {
        _backBuffer[alphaIndex] = 0xFF;
        _publishedFrame[alphaIndex] = 0xFF;
        _effectFrame[alphaIndex] = 0xFF;
    }

    _pixbuf = gdk_pixbuf_new(
        GDK_COLORSPACE_RGB,
        TRUE,
        8,
        static_cast<int>(Width),
        static_cast<int>(Height)
    );

    BuildCrtVignetteMask(
        _vignetteMask.data(),
        Width,
        Height,
        _crtVignetteIntensity
    );
}

Display::~Display()
{
    _isRunning.store(false, std::memory_order_relaxed);

    if (_pixbuf != nullptr)
    {
        g_object_unref(_pixbuf);
        _pixbuf = nullptr;
    }
}

GtkWidget* Display::GetWidget() const noexcept
{
    return _widget;
}

void Display::DrawPixel(const Color color, const int x, const int y)
{
    if (!_isRunning.load(std::memory_order_relaxed) ||
        x < 0 || y < 0 ||
        x >= static_cast<int>(Width) || y >= static_cast<int>(Height))
    {
        return;
    }

    const std::size_t pixelIndex =
        (static_cast<std::size_t>(y) * Width + static_cast<std::size_t>(x)) * 4;
    const std::uint32_t rgba = GetColor(color);

    _backBuffer[pixelIndex] = static_cast<std::uint8_t>(rgba >> 24);
    _backBuffer[pixelIndex + 1] = static_cast<std::uint8_t>(rgba >> 16);
    _backBuffer[pixelIndex + 2] = static_cast<std::uint8_t>(rgba >> 8);
    _backBuffer[pixelIndex + 3] = static_cast<std::uint8_t>(rgba);
}

void Display::Repaint()
{
    if (!_isRunning.load(std::memory_order_relaxed))
    {
        return;
    }

    {
        std::lock_guard lock(_frameMutex);
        _backBuffer.swap(_publishedFrame);
    }

    // Coalesce repaints: the emulator can complete many frames between GTK
    // iterations, and only the newest published frame is worth drawing.
    if (!_refreshScheduled.exchange(true, std::memory_order_acq_rel))
    {
        g_idle_add(OnRefreshIdle, this);
    }
}

void Display::SetSmooth(const bool smooth)
{
    _smooth = smooth;

    if (_widget != nullptr)
    {
        gtk_widget_queue_draw(_widget);
    }
}

void Display::SetCrtEffects(const bool enabled)
{
    _crtEnabled = enabled;
}

void Display::SetCrtIntensities(
    const int scanlines,
    const int fuzz,
    const int vignette,
    const int glow
)
{
    _crtScanlineIntensity = std::clamp(scanlines, 0, 100);
    _crtFuzzIntensity = std::clamp(fuzz, 0, 100);
    _crtVignetteIntensity = std::clamp(vignette, 0, 100);
    _crtGlowIntensity = std::clamp(glow, 0, 100);
    BuildCrtVignetteMask(
        _vignetteMask.data(),
        Width,
        Height,
        _crtVignetteIntensity
    );
}

void Display::SetCrtBlackLevel(const int intensity)
{
    _crtBlackLevel = std::clamp(intensity, 0, 100);
}

void Display::SetCrtLayers(
    const bool scanlines,
    const bool fuzz,
    const bool vignette,
    const bool glow
)
{
    _crtScanlines = scanlines;
    _crtFuzz = fuzz;
    _crtVignette = vignette;
    _crtGlow = glow;
}

void Display::SetTheme(const Theme theme)
{
    _theme.store(static_cast<int>(theme), std::memory_order_relaxed);
}

bool Display::SaveScreenshot(const std::string& path)
{
    std::lock_guard lock(_frameMutex);

    GdkPixbuf* image = gdk_pixbuf_new(
        GDK_COLORSPACE_RGB,
        TRUE,
        8,
        static_cast<int>(Width),
        static_cast<int>(Height)
    );

    if (image == nullptr)
    {
        return false;
    }

    const int rowStride = gdk_pixbuf_get_rowstride(image);
    auto* pixels = gdk_pixbuf_get_pixels(image);
    const std::size_t sourceRowBytes = Width * 4;

    for (std::size_t row = 0; row < Height; row++)
    {
        std::memcpy(
            pixels + static_cast<std::ptrdiff_t>(row * static_cast<std::size_t>(rowStride)),
            _publishedFrame.data() + row * sourceRowBytes,
            sourceRowBytes
        );
    }

    GError* error = nullptr;
    const gboolean saved = gdk_pixbuf_save(image, path.c_str(), "png", &error, nullptr);

    if (error != nullptr)
    {
        g_error_free(error);
    }

    g_object_unref(image);

    return saved == TRUE;
}

void Display::Close()
{
    _isRunning.store(false, std::memory_order_relaxed);
}

void Display::OnDraw(
    [[maybe_unused]] GtkDrawingArea* area,
    cairo_t* cairo,
    const int width,
    const int height,
    gpointer userData
)
{
    auto* self = static_cast<Display*>(userData);

    cairo_set_source_rgb(cairo, 0.0, 0.0, 0.0);
    cairo_paint(cairo);

    if (self == nullptr || self->_pixbuf == nullptr || width <= 0 || height <= 0)
    {
        return;
    }

    const auto viewport = Compucolor::Impl::App::LetterboxViewport(width, height);

    if (viewport.width <= 0.f || viewport.height <= 0.f)
    {
        return;
    }

    cairo_save(cairo);
    cairo_rectangle(
        cairo,
        viewport.left,
        viewport.top,
        viewport.width,
        viewport.height
    );
    cairo_clip(cairo);
    cairo_translate(cairo, viewport.left, viewport.top);
    cairo_scale(
        cairo,
        viewport.width / static_cast<double>(Width),
        viewport.height / static_cast<double>(Height)
    );
    gdk_cairo_set_source_pixbuf(cairo, self->_pixbuf, 0.0, 0.0);
    cairo_pattern_set_filter(
        cairo_get_source(cairo),
        self->_smooth ? CAIRO_FILTER_GOOD : CAIRO_FILTER_NEAREST
    );
    cairo_paint(cairo);
    cairo_restore(cairo);
}

gboolean Display::OnRefreshIdle(gpointer userData)
{
    auto* self = static_cast<Display*>(userData);

    if (self != nullptr)
    {
        self->_refreshScheduled.store(false, std::memory_order_release);
        self->RefreshPixbuf();
    }

    return G_SOURCE_REMOVE;
}

void Display::OnWidgetDestroyed(
    [[maybe_unused]] GtkWidget* widget,
    gpointer userData
)
{
    auto* self = static_cast<Display*>(userData);

    if (self != nullptr)
    {
        self->_widget = nullptr;
    }
}

void Display::RefreshPixbuf()
{
    if (!_isRunning.load(std::memory_order_relaxed) ||
        _widget == nullptr ||
        _pixbuf == nullptr)
    {
        return;
    }

    std::lock_guard lock(_frameMutex);

    const std::uint8_t* frame = _publishedFrame.data();

    if (_crtEnabled)
    {
        CrtEffectSettings settings;
        settings.scanlines = _crtScanlines;
        settings.fuzz = _crtFuzz;
        settings.vignette = _crtVignette;
        settings.glow = _crtGlow;
        settings.scanlineIntensity = _crtScanlineIntensity;
        settings.fuzzIntensity = _crtFuzzIntensity;
        settings.vignetteIntensity = _crtVignetteIntensity;
        settings.glowIntensity = _crtGlowIntensity;
        settings.blackLevelIntensity = _crtBlackLevel;
        settings.noiseState = _noiseState;

        ApplyCrtEffects(
            _publishedFrame.data(),
            _effectFrame.data(),
            _crtVignette ? _vignetteMask.data() : nullptr,
            Width,
            Height,
            settings
        );

        _noiseState = settings.noiseState;
        frame = _effectFrame.data();
    }

    const int rowStride = gdk_pixbuf_get_rowstride(_pixbuf);
    auto* pixels = gdk_pixbuf_get_pixels(_pixbuf);
    const std::size_t sourceRowBytes = Width * 4;

    for (std::size_t row = 0; row < Height; row++)
    {
        std::memcpy(
            pixels + static_cast<std::ptrdiff_t>(row * static_cast<std::size_t>(rowStride)),
            frame + row * sourceRowBytes,
            sourceRowBytes
        );
    }

    gtk_widget_queue_draw(_widget);
}

std::uint32_t Display::GetColor(const Color color) const
{
    const auto theme = static_cast<Theme>(_theme.load(std::memory_order_relaxed));

    switch (theme)
    {
        case Theme::Standard:
            switch (color)
            {
                case Color::Black:  return 0x000000FF;
                case Color::Red:    return 0xFF0000FF;
                case Color::Green:  return 0x00FF00FF;
                case Color::Yellow: return 0xFFFF00FF;
                case Color::Blue:   return 0x0000FFFF;
                case Color::Purple: return 0xFF00FFFF;
                case Color::Teal:   return 0x00FFFFFF;
                case Color::White:  return 0xFFFFFFFF;
                default:            return 0x000000FF;
            }
        case Theme::Synthwave:
            switch (color)
            {
                case Color::Black:  return 0x0B0221FF;
                case Color::Red:    return 0xFF2E88FF;
                case Color::Green:  return 0x39FF14FF;
                case Color::Yellow: return 0xFFD166FF;
                case Color::Blue:   return 0x6C5CE7FF;
                case Color::Purple: return 0xB026FFFF;
                case Color::Teal:   return 0x00F5D4FF;
                case Color::White:  return 0xF8F0FFFF;
                default:            return 0x0B0221FF;
            }
        case Theme::Gruvbox:
            switch (color)
            {
                case Color::Black:  return 0x282828FF;
                case Color::Red:    return 0xCC241DFF;
                case Color::Green:  return 0x98971AFF;
                case Color::Yellow: return 0xD79921FF;
                case Color::Blue:   return 0x458588FF;
                case Color::Purple: return 0xB16286FF;
                case Color::Teal:   return 0x689D6AFF;
                case Color::White:  return 0xEBDBB2FF;
                default:            return 0x282828FF;
            }
        case Theme::WarmRetro:
            switch (color)
            {
                case Color::Black:  return 0x1B1B1BFF;
                case Color::Red:    return 0xFF6B6BFF;
                case Color::Green:  return 0x7CFF6BFF;
                case Color::Yellow: return 0xFFD166FF;
                case Color::Blue:   return 0x5B8CFFFF;
                case Color::Purple: return 0xC678DDFF;
                case Color::Teal:   return 0x5EEAD4FF;
                case Color::White:  return 0xF8FAFCFF;
                default:            return 0x1B1B1BFF;
            }
        case Theme::AmberTerminal:
            switch (color)
            {
                case Color::Black:  return 0x0A0600FF;
                case Color::Red:    return 0xFF7A18FF;
                case Color::Green:  return 0xFFB000FF;
                case Color::Yellow: return 0xFFD479FF;
                case Color::Blue:   return 0x5A3200FF;
                case Color::Purple: return 0x8A4B00FF;
                case Color::Teal:   return 0xC97A00FF;
                case Color::White:  return 0xFFF1C9FF;
                default:            return 0x0A0600FF;
            }
        case Theme::GreenPhosphor:
            switch (color)
            {
                case Color::Black:  return 0x001005FF;
                case Color::Red:    return 0x4CE87AFF;
                case Color::Green:  return 0x39FF6AFF;
                case Color::Yellow: return 0xC6FF8AFF;
                case Color::Blue:   return 0x0E7A3AFF;
                case Color::Purple: return 0x2FAE64FF;
                case Color::Teal:   return 0x6BFFB0FF;
                case Color::White:  return 0xE6FFE6FF;
                default:            return 0x001005FF;
            }
        case Theme::Commodore64:
            switch (color)
            {
                case Color::Black:  return 0x000000FF;
                case Color::Red:    return 0x68372BFF;
                case Color::Green:  return 0x588D43FF;
                case Color::Yellow: return 0xB8C76FFF;
                case Color::Blue:   return 0x352879FF;
                case Color::Purple: return 0x6F3D86FF;
                case Color::Teal:   return 0x70A4B2FF;
                case Color::White:  return 0xFFFFFFFF;
                default:            return 0x000000FF;
            }
        case Theme::Cga:
            switch (color)
            {
                case Color::Black:  return 0x000000FF;
                case Color::Red:    return 0xAA0000FF;
                case Color::Green:  return 0x00AA00FF;
                case Color::Yellow: return 0xAA5500FF;
                case Color::Blue:   return 0x0000AAFF;
                case Color::Purple: return 0xAA00AAFF;
                case Color::Teal:   return 0x00AAAAFF;
                case Color::White:  return 0xAAAAAAFF;
                default:            return 0x000000FF;
            }
        case Theme::SolarizedDark:
            switch (color)
            {
                case Color::Black:  return 0x002B36FF;
                case Color::Red:    return 0xDC322FFF;
                case Color::Green:  return 0x859900FF;
                case Color::Yellow: return 0xB58900FF;
                case Color::Blue:   return 0x268BD2FF;
                case Color::Purple: return 0xD33682FF;
                case Color::Teal:   return 0x2AA198FF;
                case Color::White:  return 0xEEE8D5FF;
                default:            return 0x002B36FF;
            }
        case Theme::Nord:
            switch (color)
            {
                case Color::Black:  return 0x2E3440FF;
                case Color::Red:    return 0xBF616AFF;
                case Color::Green:  return 0xA3BE8CFF;
                case Color::Yellow: return 0xEBCB8BFF;
                case Color::Blue:   return 0x81A1C1FF;
                case Color::Purple: return 0xB48EADFF;
                case Color::Teal:   return 0x88C0D0FF;
                case Color::White:  return 0xECEFF4FF;
                default:            return 0x2E3440FF;
            }
        default:
            return 0x00000000;
    }
}
