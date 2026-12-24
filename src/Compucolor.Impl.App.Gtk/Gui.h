#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <gtk/gtk.h>

#include <Compucolor/CompucolorEmulatorProcessor.h>
#include <Compucolor/Keyboard/CompucolorIIKey.h>

#include <Compucolor/App/DebugFilter.h>
#include <Compucolor/App/DebugHub.h>
#include <Compucolor/App/DebugMonitor.h>
#include <Compucolor/App/OnScreenKeyMap.h>
#include <Compucolor/App/Replay/ReplayInputSink.h>
#include <Compucolor/App/Settings.h>

#include "AudioOutput.h"
#include "Display.h"
#include "KeyboardTranslator.h"

namespace Compucolor::Impl::App::Gtk
{
    // Native GTK menu bar, disk panel, preferences, dialogs, on-screen keyboard
    // and debug windows. Emulator state and input injection remain owned by
    // Program; this class is the host UI.
    class Gui {
        public:
            Gui(
                GtkApplicationWindow* window,
                std::shared_ptr<Settings> settings,
                Compucolor::CompucolorEmulatorProcessor& emulator,
                std::shared_ptr<DebugMonitor> debug,
                std::shared_ptr<DebugHub> debugHub,
                std::shared_ptr<Display> display,
                std::shared_ptr<AudioOutput> audio
            );
            ~Gui();

            Gui(const Gui&) = delete;
            Gui& operator=(const Gui&) = delete;

            bool Init();
            void Shutdown();

            void SetQuitHandler(std::function<void()> handler);

            using VirtualKeyHandler = std::function<void(
                std::uint32_t source,
                Compucolor::Keyboard::CompucolorIIKey key,
                bool down
            )>;
            void SetVirtualKeyHandler(VirtualKeyHandler handler);

            void SetReplayHandlers(
                std::function<void(const std::string&)> startRecording,
                std::function<void()> stopRecording
            );
            void SetKeyboardOverridesChanged(std::function<void()> handler);

            void SetReplayState(
                bool recording,
                const Compucolor::Impl::App::Replay::ReplayProgress& progress
            );

            void ReportError(const std::string& message);
            void ShowMessage(const std::string& message);

            void ApplyStartupSettings();

            // Refreshes status chips, the disk panel and visible debug windows.
            void Update();

            // True when a text field or editable control should receive keys.
            [[nodiscard]] bool WantsKeyboard() const;

            // Kept for parity with the SFML host; GTK widgets consume menu and
            // panel clicks before they reach the display area.
            [[nodiscard]] bool WantsMouse() const;

            void RequestQuit();
            void ToggleMenu();
            void SaveScreenshot();

            void SetSoundEnabled(bool enabled);
            void SetSoundVolume(int volume);
            void ToggleSound();

            void SetCrtEffects(bool enabled);
            void ToggleCrtEffects();
            void SetCrtScanlines(bool enabled);
            void SetCrtFuzz(bool enabled);
            void SetCrtVignette(bool enabled);
            void SetCrtGlow(bool enabled);
            void SetCrtScanlineIntensity(int intensity);
            void SetCrtFuzzIntensity(int intensity);
            void SetCrtVignetteIntensity(int intensity);
            void SetCrtGlowIntensity(int intensity);
            void SetCrtBlackLevelIntensity(int intensity);

            void OpenSaveStateBrowser();
            void OpenLoadStateBrowser();
            void ToggleReplayRecording();
            void SetPaused(bool paused);
            void TogglePause();
            void SetRealSpeed(bool enabled);
            void ToggleRealSpeed();
            void ToggleDiskPanel();
            void SetJoystickEnabled(bool enabled);
            void ToggleJoystick();
            void SetJoystickReadout(std::uint8_t x, std::uint8_t y, bool fire) noexcept;
            void ToggleOnScreenKeyboard();
            void SetOnScreenKeyboardModel(OnScreenKeyboardModel model);
            void SetOnScreenKeyboardSize(OnScreenKeyboardSize size);
            // Skip label refresh when the host window has begun teardown.
            void ResetOnScreenKeyboardModifiers(bool updateLabels = true);
            void ToggleTraceRecording();
            void ClearTraces();
            void ToggleCpuDebug();
            void ShowPreferences();
            void ShowKeyboardHelp();
            void ShowAbout();

            // GTK applies scale and fullscreen changes to the existing window.
            [[nodiscard]] bool ConsumeWindowChange();
            void SetFullscreen(bool fullscreen);
            void SetScale(int scale);
            void SetSmooth(bool smooth);

            void FocusDisplay();

        private:
            enum class BrowserMode { Mount, SaveAs, SaveReplay, SaveState, LoadState };

            struct SignalCallback;

            GtkApplicationWindow* _window;
            std::shared_ptr<Settings> _settings;
            Compucolor::CompucolorEmulatorProcessor& _emulator;
            std::shared_ptr<DebugMonitor> _debug;
            std::shared_ptr<DebugHub> _debugHub;
            std::shared_ptr<Display> _display;
            std::shared_ptr<AudioOutput> _audio;

            std::function<void()> _quit;
            std::function<void(const std::string&)> _startReplayRecording;
            std::function<void()> _stopReplayRecording;
            VirtualKeyHandler _injectVirtualKey;

            bool _ready = false;
            bool _menuVisible = true;
            bool _showDiskPanel = false;
            bool _showKeyboardPanel = false;
            std::set<Compucolor::Keyboard::CompucolorIIKey> _latchedVirtualKeys;
            bool _showCpuDebug = false;
            bool _showMemoryDebug = false;
            bool _showPortDebug = false;
            bool _showTraceDebug = false;
            bool _showTms5501Debug = false;
            bool _showSmc5027Debug = false;
            bool _showReplayStatus = false;
            bool _replayRecording = false;
            Compucolor::Impl::App::Replay::ReplayProgress _replayProgress{};
            bool _debugRecording = false;
            bool _windowChanged = false;

            std::uint8_t _joystickReadoutX = 0;
            std::uint8_t _joystickReadoutY = 255;
            bool _joystickReadoutFire = false;

            GSimpleActionGroup* _actionGroup = nullptr;
            GtkWidget* _menuBar = nullptr;
            guint _menuFocusRestoreIdle = 0;
            GtkWidget* _contentBox = nullptr;
            GtkWidget* _diskPanel = nullptr;
            GtkWidget* _diskNameLabels[2] = {};
            GtkWidget* _ejectButtons[2] = {};
            GtkWidget* _saveButtons[2] = {};
            GtkWidget* _saveAsButtons[2] = {};
            GtkWidget* _statusLabel = nullptr;
            GtkWidget* _chipsLabel = nullptr;
            guint _statusTimeout = 0;

            GtkWindow* _keyboardWindow = nullptr;
            GtkWidget* _keyboardGrid = nullptr;
            GtkWidget* _keyboardModelDrop = nullptr;
            GtkWidget* _keyboardSizeDrop = nullptr;
            std::map<Compucolor::Keyboard::CompucolorIIKey, GtkWidget*> _onScreenButtons;
            std::map<Compucolor::Keyboard::CompucolorIIKey, std::string> _onScreenLabels;

            GtkWidget* _keyboardCaptureButton = nullptr;
            GtkWidget* _keyboardCaptureCancelButton = nullptr;
            GtkWidget* _keyboardTargetDrop = nullptr;
            GtkWidget* _keyboardTargetShift = nullptr;
            GtkWidget* _keyboardAddOverrideButton = nullptr;
            GtkWidget* _keyboardResetOverridesButton = nullptr;
            GtkWidget* _keyboardOverrideHint = nullptr;
            GtkWidget* _keyboardOverrideList = nullptr;
            std::vector<Compucolor::Keyboard::CompucolorIIKey> _keyboardTargetKeys;
            std::optional<HostKeyOverride> _capturedHostKey;
            bool _keyboardCaptureActive = false;
            std::function<void()> _keyboardOverridesChanged;

            GtkWindow* _preferencesWindow = nullptr;
            GtkWidget* _prefFullscreen = nullptr;
            GtkWidget* _prefScale = nullptr;
            GtkWidget* _prefSmooth = nullptr;
            GtkWidget* _prefTheme = nullptr;
            GtkWidget* _prefCrtEnabled = nullptr;
            GtkWidget* _prefCrtScanlines = nullptr;
            GtkWidget* _prefCrtFuzz = nullptr;
            GtkWidget* _prefCrtVignette = nullptr;
            GtkWidget* _prefCrtGlow = nullptr;
            GtkWidget* _prefCrtScanlineIntensity = nullptr;
            GtkWidget* _prefCrtFuzzIntensity = nullptr;
            GtkWidget* _prefCrtVignetteIntensity = nullptr;
            GtkWidget* _prefCrtGlowIntensity = nullptr;
            GtkWidget* _prefCrtBlackLevelIntensity = nullptr;
            GtkWidget* _prefSoundEnabled = nullptr;
            GtkWidget* _prefSoundVolume = nullptr;
            GtkWidget* _prefCharset = nullptr;
            GtkWidget* _prefRom = nullptr;
            GtkWidget* _prefSpeed = nullptr;
            bool _updatingControls = false;

            GtkWindow* _helpWindow = nullptr;
            GtkWindow* _aboutWindow = nullptr;

            GtkWindow* _cpuWindow = nullptr;
            GtkWidget* _cpuStateLabel = nullptr;
            GtkWidget* _cpuRegistersLabel = nullptr;
            GtkWidget* _cpuFlagsLabel = nullptr;
            GtkWidget* _cpuInstructionLabel = nullptr;
            GtkWidget* _cpuPauseButton = nullptr;

            GtkWindow* _memoryWindow = nullptr;
            GtkWidget* _memoryAddressEntry = nullptr;
            GtkWidget* _memoryRegionLabel = nullptr;
            GtkWidget* _memoryText = nullptr;
            GtkWidget* _memoryEditAddress = nullptr;
            GtkWidget* _memoryEditValue = nullptr;
            GtkWidget* _memoryApplyButton = nullptr;
            std::uint16_t _memoryViewAddress = 0x4000;

            GtkWindow* _portsWindow = nullptr;
            GtkWidget* _portRecord = nullptr;
            GtkWidget* _portFilterEnabled = nullptr;
            GtkWidget* _portFilterStop = nullptr;
            GtkWidget* _portFilterRange = nullptr;
            GtkWidget* _portFrom = nullptr;
            GtkWidget* _portTo = nullptr;
            GtkWidget* _portDirection = nullptr;
            GtkWidget* _portTriggered = nullptr;
            GtkWidget* _portJoystickLabel = nullptr;
            GtkWidget* _portText = nullptr;
            DebugFilter _portFilter{};

            GtkWindow* _traceWindow = nullptr;
            GtkWidget* _traceRecord = nullptr;
            GtkWidget* _traceFilterEnabled = nullptr;
            GtkWidget* _traceFilterStop = nullptr;
            GtkWidget* _traceFilterRange = nullptr;
            GtkWidget* _tracePcFrom = nullptr;
            GtkWidget* _tracePcTo = nullptr;
            GtkWidget* _traceTextFilter = nullptr;
            GtkWidget* _traceTriggered = nullptr;
            GtkWidget* _traceText = nullptr;
            DebugFilter _instructionFilter{};

            GtkWindow* _tmsWindow = nullptr;
            GtkWidget* _tmsLabel = nullptr;

            GtkWindow* _smcWindow = nullptr;
            GtkWidget* _smcLabel = nullptr;

            GtkWindow* _replayWindow = nullptr;
            GtkWidget* _replayLabel = nullptr;

            BrowserMode _browserMode = BrowserMode::Mount;
            int _browserDrive = 0;
            std::string _browserDir;
            std::string _browserFile;

            void BuildMenu();
            void BuildMainContent();
            void BuildDiskPanel();
            void BuildKeyboardWindow();
            void BuildPreferences();
            void BuildHelpWindow();
            void BuildAboutWindow();
            void BuildDebugWindows();

            GtkWindow* CreateWindow(
                const char* title,
                int width,
                int height,
                GtkWidget* content
            );
            static gboolean OnChildWindowClose(GtkWindow* window, gpointer userData);
            static gboolean OnStatusTimeout(gpointer userData);
            static void OnMenuPopoverClosed(GtkPopover* popover, gpointer userData);
            static gboolean OnMenuFocusRestore(gpointer userData);
            void WatchMenuPopovers(GtkWidget* widget);

            void AddAction(const char* name, std::function<void()> handler);
            void AddToggleAction(
                const char* name,
                bool initial,
                std::function<void(bool)> handler
            );
            void AddScaleAction(int initial);
            static void OnActionActivated(
                GSimpleAction* action,
                GVariant* parameter,
                gpointer userData
            );
            static void OnActionChangeState(
                GSimpleAction* action,
                GVariant* parameter,
                gpointer userData
            );
            void DispatchChangeState(
                const char* name,
                GVariant* parameter,
                GSimpleAction* action
            );
            void DispatchAction(
                const char* name,
                GVariant* parameter,
                GSimpleAction* action
            );
            void UpdateActions();
            void SetToggleState(const char* name, bool value);
            void SetActionEnabled(const char* name, bool enabled);
            void SetScaleState(int scale);

            void ShowStatus(const std::string& message);
            void UpdateStatusChips();
            void UpdateDiskPanel();
            void UpdateDebugWindows();
            void UpdateCpuDebug();
            void UpdateMemoryDebug();
            void UpdatePortDebug();
            void UpdateTraceDebug();
            void UpdateTms5501Debug();
            void UpdateSmc5027Debug();
            void UpdateReplayDebug();
            void SyncPreferences();
            void RefreshKeyboardOverrideList();
            void SaveKeyboardOverrides(
                const std::vector<HostKeyOverride>& overrides
            );

            void ApplyMachineSettings();
            void ApplySoundSettings();
            void ApplyCrtSettings();

            void SaveState(const std::string& path);
            void LoadState(const std::string& path);
            void OpenBrowser(BrowserMode mode, int drive);
            void AcceptBrowser(const std::string& path);
            bool MountDisk(int drive, const std::string& path);
            void EjectDisk(int drive);
            void SaveDisk(int drive);
            static void OnFileChosen(GObject* source, GAsyncResult* result, gpointer userData);

            void GuardUnsaved(const std::vector<int>& drives, std::function<void()> action);
            [[nodiscard]] bool IsModified(int drive) const;
            static void OnUnsavedChosen(GObject* source, GAsyncResult* result, gpointer userData);

            void ShowErrorDialog(const std::string& message);
            static void OnErrorChosen(GObject* source, GAsyncResult* result, gpointer userData);

            void RebuildOnScreenKeyboard();
            void UpdateOnScreenButtonLabels();
            static void OnOnScreenKeyClicked(GtkButton* button, gpointer userData);
            static void OnKeyboardLayoutChanged(GObject* object, GParamSpec* spec, gpointer userData);

            static void OnPreferenceToggled(GtkCheckButton* button, gpointer userData);
            static void OnPreferenceScaleChanged(GtkRange* range, gpointer userData);
            static void OnPreferenceSpinChanged(GtkSpinButton* spin, gpointer userData);
            static void OnPreferenceDropChanged(GObject* object, GParamSpec* spec, gpointer userData);
            static void OnQuestionClicked(GtkButton* button, gpointer userData);
            static void OnKeyboardCaptureClicked(GtkButton* button, gpointer userData);
            static void OnKeyboardCaptureCancelClicked(GtkButton* button, gpointer userData);
            static gboolean OnKeyboardCaptureKey(
                GtkEventControllerKey* controller,
                guint keyval,
                guint keycode,
                GdkModifierType state,
                gpointer userData
            );
            static void OnKeyboardOverrideAddClicked(GtkButton* button, gpointer userData);
            static void OnKeyboardOverrideResetClicked(GtkButton* button, gpointer userData);
            static void OnKeyboardOverrideRemoveClicked(GtkButton* button, gpointer userData);
            static void OnKeyboardTargetChanged(GObject* object, GParamSpec* spec, gpointer userData);
            static void OnMemoryGotoClicked(GtkButton* button, gpointer userData);
            static void OnMemoryApplyClicked(GtkButton* button, gpointer userData);
            static void OnCpuControlClicked(GtkButton* button, gpointer userData);
            static void OnDiskControlClicked(GtkButton* button, gpointer userData);
            static void OnDebugRecordToggled(GtkCheckButton* button, gpointer userData);
            static void OnDebugButtonClicked(GtkButton* button, gpointer userData);

            void ToggleChildWindow(GtkWindow* window, bool& flag, bool visible);

            static const char* DriveLabel(int drive);
            static const char* DiskSettingKey(int drive);
            static const char* MemoryRegion(std::uint16_t address);
            static const char* PortDevice(std::uint8_t port);
            static std::string ByteBits(std::uint8_t value);
            static bool ParseHexAddress(const char* text, std::uint16_t& address);
            static std::string ReadEntryText(GtkWidget* entry);
            static void SetEntryText(GtkWidget* entry, const std::string& text);
            static int SelectedIndex(GtkWidget* dropDown);
            static void SetSelectedIndex(GtkWidget* dropDown, int index);
            static GtkWidget* MakeDropDown(
                std::initializer_list<const char*> labels,
                int selected
            );
        };
}
