#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtk/gtk.h>

#include <Compucolor/CompucolorEmulatorProcessor.h>
#include <Compucolor/Common/PluginManager.h>
#include <Compucolor/Common/IConfiguration.h>
#include <Compucolor/Logger/ConsoleLoggerProvider.h>
#include <Compucolor/Keyboard/CompucolorIIKey.h>

#include <Compucolor/App/AsciiKeyMap.h>
#include <Compucolor/App/Configuration.h>
#include <Compucolor/App/DebugHub.h>
#include <Compucolor/App/DebugMonitor.h>
#include <Compucolor/App/JsonlDebugSink.h>
#include <Compucolor/App/JoystickMouseMapper.h>
#include <Compucolor/App/ProgramArguments.h>
#include <Compucolor/App/Replay/InputRecorder.h>
#include <Compucolor/App/Replay/ReplayEvent.h>
#include <Compucolor/App/Replay/ReplayInputSink.h>
#include <Compucolor/App/Settings.h>

#include "AudioOutput.h"
#include "Display.h"
#include "Gui.h"
#include "Hotkeys.h"
#include "KeyboardTranslator.h"

namespace Compucolor::Impl::App::Gtk
{
    // GTK host application. Construction loads settings/config, creates the
    // GtkApplicationWindow and host services, builds the plugin manager and
    // initializes the GUI. Run() owns the GTK main loop and the emulator
    // lifecycle.
    class Program {
        public:
            explicit Program(ProgramArguments arguments = {});
            ~Program();

            Program(const Program&) = delete;
            Program& operator=(const Program&) = delete;

            // Starts the emulator and runs the GTK main loop until the window
            // or menu quits, then releases keys, stops emulation and saves
            // settings.
            int Run();

            // Used by the File menu replay-recording actions.
            void StartReplayRecording(const std::string& path);
            void StopReplayRecording();
            [[nodiscard]] bool IsReplayRecording() const;

        private:
            using EmulatedKey = Compucolor::Keyboard::CompucolorIIKey;
            using VirtualKeySource = std::uint32_t;

            std::string _settingsPath;
            ProgramArguments _arguments;
            std::string _recordingPath;
            bool _wasReplayActive = false;
            std::shared_ptr<Settings> _settings;
            GtkApplication* _application = nullptr;
            GtkApplicationWindow* _window = nullptr;
            std::shared_ptr<Compucolor::Logger::ConsoleLoggerProvider> _loggerProvider;
            std::shared_ptr<Compucolor::Common::IConfiguration> _configuration;
            std::shared_ptr<Display> _display;
            std::shared_ptr<AudioOutput> _audio;
            std::shared_ptr<Compucolor::Common::IPluginManager> _manager;
            std::shared_ptr<DebugMonitor> _debugMonitor;
            std::shared_ptr<JsonlDebugSink> _jsonlSink;
            std::shared_ptr<DebugHub> _debugHub;
            std::shared_ptr<Compucolor::Impl::App::Replay::InputRecorder> _inputRecorder;
            std::shared_ptr<Compucolor::Impl::App::Replay::ReplayInputSink> _replaySink;
            std::unique_ptr<Compucolor::CompucolorEmulatorProcessor> _emulator;
            std::unique_ptr<Gui> _gui;
            std::unique_ptr<KeyboardTranslator> _keyboardTranslator;
            std::vector<HostKeyOverride> _keyboardOverrides;
            mutable JoystickMouseMapper _joystickMapper;

            // Emulated keys currently held by each physical key (GDK keyval).
            mutable std::map<guint, std::vector<EmulatedKey>> _pressedKeys;

            // Emulated keys held by the mouse-driven on-screen keyboard. Each
            // button gets its own source so modifier latches can stay down
            // independently of one-shot key taps.
            mutable std::map<VirtualKeySource, std::vector<EmulatedKey>> _pressedVirtualKeys;

            // Number of physical or virtual sources holding each emulated key.
            mutable std::map<EmulatedKey, std::size_t> _keyPressCounts;

            // Some desktop environments swallow the release of the Super key,
            // which is mapped to the CC2 AUTO command. AUTO is a one-shot
            // command, so release it automatically if its keyup never arrives.
            mutable std::map<guint, std::chrono::steady_clock::time_point>
                _oneShotKeyPressTimes;

            // Serialized key input queue. The CC2 keyboard matrix is scanned by
            // software; overlapping key transitions can produce phantom chars.
            struct QueuedKeyEvent {
                guint physical = 0;
                bool down = false;
                std::vector<EmulatedKey> keys;
            };

            mutable std::deque<QueuedKeyEvent> _keyEventQueue;
            mutable std::optional<guint> _queueActivePhysical;
            mutable std::chrono::steady_clock::time_point _queueActiveSince{};
            mutable std::chrono::steady_clock::time_point _queueLastRelease{};

            guint _housekeepingTimer = 0;
            guint _uiTimer = 0;
            bool _running = false;
            bool _exiting = false;

            // Returns true when the event was consumed by the host.
            bool ProcessKeyPress(guint keyval, guint keycode, GdkModifierType state);
            void ProcessKeyRelease(guint keyval, guint keycode) const;

            // Publishes the mouse-driven joystick state unless replay owns it.
            // Releasing on every gate transition avoids stuck FIRE.
            void UpdateJoystick() const;

            [[nodiscard]] bool CanUseJoystickMouse() const;

            std::string RequireSetting(const std::string& key) const;

            static std::shared_ptr<Settings> LoadSettings(const std::string& path);

            // Alt is reserved for host shortcuts (see Hotkeys.h). Returns
            // true when the event must not reach the emulated keyboard,
            // including unbound Alt chords.
            bool HandleHotkey(guint keyval, GdkModifierType state);

            void DispatchHotkey(HotkeyAction action);

            // Applies the current fullscreen/scale settings to the existing
            // window; GTK4 has no direct resize call, so the display's size
            // request carries the scaled 384x256 geometry.
            void ApplyWindowChange();

            void InstallInputControllers();

            // Presses and releases physical keys while reference-counting
            // their corresponding emulated keys.
            void PressPhysicalKeys(
                guint physical,
                std::vector<EmulatedKey> keys
            ) const;

            void ReleasePhysicalKey(guint physical) const;

            void ApplyPressPhysicalKeys(
                guint physical,
                std::vector<EmulatedKey> keys
            ) const;

            void ForceReleasePhysicalKey(guint physical) const;

            void DrainKeyQueue() const;

            // GUI-driven key injection. Replay owns the keyboard while active,
            // so virtual presses obey the same gate as host key events.
            void InjectVirtualKey(VirtualKeySource source, EmulatedKey key, bool down) const;

            void PressVirtualKeys(VirtualKeySource source, std::vector<EmulatedKey> keys) const;

            void ReleaseVirtualKey(VirtualKeySource source) const;

            void ReleaseAllKeys() const;

            void ReleaseStuckOneShotKeys() const;

            void PressChord(guint physical, const KeyChord& chord) const;

            void ApplyReplayEvent(const Compucolor::Impl::App::Replay::ReplayEvent& event) const;
            void ApplyStartupReplayOptions();

            static gboolean OnHousekeeping(gpointer userData);
            static gboolean OnUiTick(gpointer userData);
            static gboolean OnCloseRequest(GtkWindow* window, gpointer userData);
            static void OnActivate(GApplication* application, gpointer userData);
            static gboolean OnKeyPressed(
                GtkEventControllerKey* controller,
                guint keyval,
                guint keycode,
                GdkModifierType state,
                gpointer userData
            );
            static gboolean OnKeyReleased(
                GtkEventControllerKey* controller,
                guint keyval,
                guint keycode,
                GdkModifierType state,
                gpointer userData
            );
            static void OnMotion(
                GtkEventControllerMotion* controller,
                double x,
                double y,
                gpointer userData
            );
            static void OnClickPressed(
                GtkGestureClick* gesture,
                int pressCount,
                double x,
                double y,
                gpointer userData
            );
            static void OnClickReleased(
                GtkGestureClick* gesture,
                int pressCount,
                double x,
                double y,
                gpointer userData
            );
            static void OnFocusLeave(
                GtkEventControllerFocus* controller,
                gpointer userData
            );
    };
}
