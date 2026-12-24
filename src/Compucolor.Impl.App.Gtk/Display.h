#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

#include <gtk/gtk.h>

#include <Compucolor/Common/IDisplay.h>

#include "Theme.h"

namespace Compucolor::Impl::App::Gtk
{
    // GtkDrawingArea-backed display. The emulator thread paints into a back
    // buffer, Repaint publishes a completed frame and schedules a GTK redraw,
    // and the GTK main thread applies CRT effects and blits the letterboxed
    // 384x256 image with Cairo.
    class Display: public Compucolor::Common::IDisplay {
        public:
            Display();
            ~Display() override;

            Display(const Display&) = delete;
            Display& operator=(const Display&) = delete;

            [[nodiscard]] GtkWidget* GetWidget() const noexcept;

            void DrawPixel(Compucolor::Common::Color color, int x, int y) override;
            void Repaint() override;

            void SetSmooth(bool smooth);

            // Optional CRT-style layers applied to the raw frame before it is
            // uploaded to the drawing area. Screenshots stay raw.
            void SetCrtEffects(bool enabled);
            void SetCrtLayers(bool scanlines, bool fuzz, bool vignette, bool glow);
            void SetCrtIntensities(int scanlines, int fuzz, int vignette, int glow);
            void SetCrtBlackLevel(int intensity);

            // Selects the palette used to convert hardware colours to RGBA.
            void SetTheme(Theme theme);

            // Writes the most recent complete frame as a PNG.
            bool SaveScreenshot(const std::string& path);

            void Close() override;

        private:
            static constexpr std::size_t Width = 384;
            static constexpr std::size_t Height = 256;
            static constexpr std::size_t FrameSize = Width * Height * 4;

            std::atomic<int> _theme{
                static_cast<int>(Theme::Standard)
            };
            GtkWidget* _widget = nullptr;
            GdkPixbuf* _pixbuf = nullptr;

            std::mutex _frameMutex;
            std::array<std::uint8_t, FrameSize> _backBuffer{};
            std::array<std::uint8_t, FrameSize> _publishedFrame{};
            std::array<std::uint8_t, FrameSize> _effectFrame{};
            std::array<std::uint8_t, Width * Height> _vignetteMask{};

            bool _smooth = false;
            bool _crtEnabled = false;
            bool _crtScanlines = true;
            bool _crtFuzz = true;
            bool _crtVignette = true;
            bool _crtGlow = true;
            int _crtScanlineIntensity = 35;
            int _crtFuzzIntensity = 35;
            int _crtVignetteIntensity = 35;
            int _crtGlowIntensity = 35;
            int _crtBlackLevel = 25;
            std::uint32_t _noiseState = 0x9E3779B9u;
            std::atomic<bool> _isRunning{true};
            std::atomic<bool> _refreshScheduled{false};

            static void OnDraw(
                GtkDrawingArea* area,
                cairo_t* cairo,
                int width,
                int height,
                gpointer userData
            );

            static gboolean OnRefreshIdle(gpointer userData);
            static void OnWidgetDestroyed(GtkWidget* widget, gpointer userData);

            void RefreshPixbuf();
            [[nodiscard]] std::uint32_t GetColor(Compucolor::Common::Color color) const;
    };
}
