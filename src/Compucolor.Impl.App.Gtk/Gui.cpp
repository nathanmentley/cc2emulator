#include "Gui.h"

#include "Hotkeys.h"
#include "KeyboardTranslator.h"
#include "Theme.h"

#include <Compucolor/App/DebugDisassembler.h>
#include <Compucolor/App/OnScreenKeyMap.h>
#include <Compucolor/App/Replay/ReplayKeyNames.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <exception>
#include <iomanip>
#include <limits>
#include <sstream>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

using Compucolor::Keyboard::CompucolorIIKey;

using Compucolor::Impl::App::DebugFilter;
using Compucolor::Impl::App::DebugPortDirection;
using Compucolor::Impl::App::IsLatchedOnScreenModifier;
using Compucolor::Impl::App::OnScreenKeyboardModel;
using Compucolor::Impl::App::OnScreenKeyboardModelName;
using Compucolor::Impl::App::OnScreenKeyboardSize;
using Compucolor::Impl::App::OnScreenKeyboardSizeName;
using Compucolor::Impl::App::OnScreenKeyRows;
using Compucolor::Impl::App::ParseOnScreenKeyboardModel;
using Compucolor::Impl::App::ParseOnScreenKeyboardSize;
using Compucolor::Impl::App::Replay::ReplayKeyNames;
using Compucolor::Impl::App::Gtk::Gui;
using Compucolor::Impl::App::Gtk::HostKeyOverride;
using Compucolor::Impl::App::Gtk::KeyboardTranslator;
using Compucolor::Impl::App::Gtk::HotkeyAction;
using Compucolor::Impl::App::Gtk::ScaleHotkey;
using Compucolor::Impl::App::Gtk::Shortcut;
using Compucolor::Impl::App::Gtk::ThemeFromInt;
using Compucolor::Impl::App::Gtk::ThemeNames;
using Compucolor::Impl::App::Gtk::ThemeCount;
using Compucolor::Impl::App::Gtk::ToString;

namespace
{
    constexpr const char* DiskExtension = ".ccvf";
    constexpr const char* StateExtension = ".json";
    constexpr const char* ReplayFileNameSuffix = ".cc2replay.json";

    // Virtual sources only need to be unique within Program's virtual-key map.
    // Keeping latches and one-shot taps in separate ranges avoids collisions.
    constexpr std::uint32_t LatchSourceBase = 0x0000'1000u;
    constexpr std::uint32_t TapSourceBase = 0x0000'2000u;

    struct ActionData {
        Gui* self = nullptr;
        bool stateful = false;
        bool scale = false;
        std::function<void()> handler;
        std::function<void(bool)> toggle;
    };

    void DestroyActionData(gpointer data)
    {
        delete static_cast<ActionData*>(data);
    }

    ActionData* GetActionData(GSimpleAction* action)
    {
        return static_cast<ActionData*>(
            g_object_get_data(G_OBJECT(action), "cc2-action-data")
        );
    }

    std::string MakeChipText(const std::vector<std::string>& chips)
    {
        std::string text;

        for (const std::string& chip : chips)
        {
            if (!text.empty())
            {
                text += "   ";
            }

            text += chip;
        }

        return text;
    }

    GtkWidget* MakeLabel(const char* text, bool dim = false)
    {
        GtkWidget* label = gtk_label_new(text);
        gtk_widget_set_halign(label, GTK_ALIGN_START);

        if (dim)
        {
            gtk_widget_add_css_class(label, "dim-label");
        }

        return label;
    }

    GtkWidget* MakeWrappedLabel(const char* text, bool dim = false)
    {
        GtkWidget* label = MakeLabel(text, dim);
        gtk_label_set_wrap(GTK_LABEL(label), TRUE);
        gtk_label_set_selectable(GTK_LABEL(label), TRUE);
        return label;
    }

    std::string KeyboardKeyLabel(const CompucolorIIKey key)
    {
        for (const auto& row : OnScreenKeyRows(OnScreenKeyboardModel::Deluxe))
        {
            for (const auto& entry : row.keys)
            {
                if (entry.key == key)
                {
                    return std::string(row.title) + ": " + entry.label;
                }
            }
        }

        return ReplayKeyNames::ToString(key);
    }

    GtkWidget* MakeSectionLabel(const char* text)
    {
        GtkWidget* label = gtk_label_new(text);
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_widget_add_css_class(label, "heading");

        return label;
    }

    GtkWidget* MakeQuestionButton(const char* tooltip)
    {
        GtkWidget* button = gtk_button_new_with_label("?");
        gtk_widget_add_css_class(button, "circular");
        gtk_widget_add_css_class(button, "flat");
        gtk_widget_set_tooltip_text(button, tooltip);

        return button;
    }

    GtkWidget* MakeScrollableText()
    {
        GtkWidget* view = gtk_text_view_new();
        gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
        gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), FALSE);
        gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
        gtk_widget_set_hexpand(view, TRUE);
        gtk_widget_set_vexpand(view, TRUE);

        GtkWidget* scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), view);
        gtk_widget_set_hexpand(scroll, TRUE);
        gtk_widget_set_vexpand(scroll, TRUE);
        gtk_widget_set_size_request(scroll, 320, 180);

        return scroll;
    }

    GtkWidget* GetTextViewChild(GtkWidget* scroll)
    {
        return gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(scroll));
    }

    void SetText(GtkWidget* view, const std::string& text)
    {
        gtk_text_buffer_set_text(
            gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)),
            text.c_str(),
            -1
        );
    }

    std::string FormatHex(const std::uint32_t value, const int digits)
    {
        std::ostringstream out;
        out << std::uppercase << std::hex << std::setfill('0') << std::setw(digits) << value;
        return out.str();
    }

    struct FileChosenContext {
        Gui* self = nullptr;
        int mode = 0;
    };

    struct UnsavedContext {
        Gui* self = nullptr;
        std::vector<int> drives;
        std::function<void()> action;
    };

    void InstallAppCss()
    {
        static bool installed = false;

        if (installed)
        {
            return;
        }

        GtkCssProvider* provider = gtk_css_provider_new();
        gtk_css_provider_load_from_string(
            provider,
            ".monospace { font-family: monospace; }"
        );
        gtk_style_context_add_provider_for_display(
            gdk_display_get_default(),
            GTK_STYLE_PROVIDER(provider),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
        g_object_unref(provider);
        installed = true;
    }
}

Gui::Gui(
    GtkApplicationWindow* window,
    std::shared_ptr<Settings> settings,
    Compucolor::CompucolorEmulatorProcessor& emulator,
    std::shared_ptr<DebugMonitor> debug,
    std::shared_ptr<DebugHub> debugHub,
    std::shared_ptr<Display> display,
    std::shared_ptr<AudioOutput> audio
):
    _window(window),
    _settings(std::move(settings)),
    _emulator(emulator),
    _debug(std::move(debug)),
    _debugHub(std::move(debugHub)),
    _display(std::move(display)),
    _audio(std::move(audio)),
    _debugRecording(_debugHub && _debugHub->IsEnabled())
{
}

Gui::~Gui()
{
    Shutdown();
}

bool Gui::Init()
{
    InstallAppCss();

    _actionGroup = g_simple_action_group_new();
    gtk_widget_insert_action_group(
        GTK_WIDGET(_window),
        "win",
        G_ACTION_GROUP(_actionGroup)
    );

    _contentBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(GTK_WINDOW(_window), _contentBox);

    BuildMenu();
    BuildDiskPanel();
    BuildMainContent();
    BuildKeyboardWindow();
    BuildPreferences();
    BuildHelpWindow();
    BuildAboutWindow();
    BuildDebugWindows();

    _ready = true;

    SyncPreferences();
    UpdateActions();
    UpdateStatusChips();
    UpdateDiskPanel();
    UpdateOnScreenButtonLabels();

    return _ready;
}

void Gui::Shutdown()
{
    if (_statusTimeout != 0)
    {
        g_source_remove(_statusTimeout);
        _statusTimeout = 0;
    }

    if (_menuFocusRestoreIdle != 0)
    {
        g_source_remove(_menuFocusRestoreIdle);
        _menuFocusRestoreIdle = 0;
    }

    const std::array<GtkWindow*, 11> windows = {
        _keyboardWindow,
        _preferencesWindow,
        _helpWindow,
        _aboutWindow,
        _cpuWindow,
        _memoryWindow,
        _portsWindow,
        _traceWindow,
        _tmsWindow,
        _smcWindow,
        _replayWindow
    };

    for (GtkWindow* window : windows)
    {
        if (window != nullptr)
        {
            gtk_window_destroy(window);
        }
    }

    _keyboardWindow = nullptr;
    _preferencesWindow = nullptr;
    _helpWindow = nullptr;
    _aboutWindow = nullptr;
    _cpuWindow = nullptr;
    _memoryWindow = nullptr;
    _portsWindow = nullptr;
    _traceWindow = nullptr;
    _tmsWindow = nullptr;
    _smcWindow = nullptr;
    _replayWindow = nullptr;

    if (_actionGroup != nullptr)
    {
        g_object_unref(_actionGroup);
        _actionGroup = nullptr;
    }

    _ready = false;
}

void Gui::SetQuitHandler(std::function<void()> handler)
{
    _quit = std::move(handler);
}

void Gui::SetVirtualKeyHandler(VirtualKeyHandler handler)
{
    _injectVirtualKey = std::move(handler);
}

void Gui::SetReplayHandlers(
    std::function<void(const std::string&)> startRecording,
    std::function<void()> stopRecording
)
{
    _startReplayRecording = std::move(startRecording);
    _stopReplayRecording = std::move(stopRecording);
}

void Gui::SetKeyboardOverridesChanged(std::function<void()> handler)
{
    _keyboardOverridesChanged = std::move(handler);

    if (_keyboardOverridesChanged)
    {
        _keyboardOverridesChanged();
    }
}

void Gui::SetReplayState(
    const bool recording,
    const Compucolor::Impl::App::Replay::ReplayProgress& progress
)
{
    _replayRecording = recording;
    _replayProgress = progress;
    UpdateActions();
    UpdateStatusChips();
}

void Gui::ReportError(const std::string& message)
{
    ShowErrorDialog(message);
}

void Gui::ShowMessage(const std::string& message)
{
    ShowStatus(message);
}

void Gui::SetSoundEnabled(const bool enabled)
{
    _settings->SetBool("sound_enabled", enabled);

    if (_audio)
    {
        _audio->SetEnabled(enabled);
    }

    ShowStatus(enabled ? "Sound enabled" : "Sound muted");
    UpdateActions();
}

void Gui::SetSoundVolume(const int volume)
{
    const int clamped = std::clamp(volume, 0, 100);
    _settings->SetInt("sound_volume", clamped);

    if (_audio)
    {
        _audio->SetVolume(static_cast<float>(clamped) / 100.0f);
    }

    SyncPreferences();
}

void Gui::ToggleSound()
{
    SetSoundEnabled(!_settings->GetBool("sound_enabled"));
}

void Gui::ApplyCrtSettings()
{
    _display->SetCrtEffects(_settings->GetBool("crt_effects"));
    _display->SetCrtLayers(
        _settings->GetBool("crt_scanlines"),
        _settings->GetBool("crt_fuzz"),
        _settings->GetBool("crt_vignette"),
        _settings->GetBool("crt_glow")
    );
    _display->SetCrtIntensities(
        _settings->GetInt("crt_scanline_intensity"),
        _settings->GetInt("crt_fuzz_intensity"),
        _settings->GetInt("crt_vignette_intensity"),
        _settings->GetInt("crt_glow_intensity")
    );
    _display->SetCrtBlackLevel(_settings->GetInt("crt_black_level"));
}

void Gui::SetCrtEffects(const bool enabled)
{
    _settings->SetBool("crt_effects", enabled);
    ApplyCrtSettings();
    SyncPreferences();
}

void Gui::ToggleCrtEffects()
{
    const bool enabled = !_settings->GetBool("crt_effects");
    SetCrtEffects(enabled);
    ShowStatus(std::string("CRT effects ") + (enabled ? "enabled" : "disabled"));
}

void Gui::SetCrtScanlineIntensity(const int intensity)
{
    _settings->SetInt("crt_scanline_intensity", std::clamp(intensity, 0, 100));
    ApplyCrtSettings();
}

void Gui::SetCrtFuzzIntensity(const int intensity)
{
    _settings->SetInt("crt_fuzz_intensity", std::clamp(intensity, 0, 100));
    ApplyCrtSettings();
}

void Gui::SetCrtVignetteIntensity(const int intensity)
{
    _settings->SetInt("crt_vignette_intensity", std::clamp(intensity, 0, 100));
    ApplyCrtSettings();
}

void Gui::SetCrtGlowIntensity(const int intensity)
{
    _settings->SetInt("crt_glow_intensity", std::clamp(intensity, 0, 100));
    ApplyCrtSettings();
}

void Gui::SetCrtBlackLevelIntensity(const int intensity)
{
    _settings->SetInt("crt_black_level", std::clamp(intensity, 0, 100));
    ApplyCrtSettings();
}

void Gui::SetCrtScanlines(const bool enabled)
{
    _settings->SetBool("crt_scanlines", enabled);
    ApplyCrtSettings();
}

void Gui::SetCrtFuzz(const bool enabled)
{
    _settings->SetBool("crt_fuzz", enabled);
    ApplyCrtSettings();
}

void Gui::SetCrtVignette(const bool enabled)
{
    _settings->SetBool("crt_vignette", enabled);
    ApplyCrtSettings();
}

void Gui::SetCrtGlow(const bool enabled)
{
    _settings->SetBool("crt_glow", enabled);
    ApplyCrtSettings();
}

void Gui::OpenSaveStateBrowser()
{
    OpenBrowser(BrowserMode::SaveState, 0);
}

void Gui::OpenLoadStateBrowser()
{
    OpenBrowser(BrowserMode::LoadState, 0);
}

void Gui::ToggleReplayRecording()
{
    if (_replayRecording)
    {
        if (_stopReplayRecording)
        {
            _stopReplayRecording();
        }

        return;
    }

    if (_startReplayRecording)
    {
        OpenBrowser(BrowserMode::SaveReplay, 0);
    }
    else
    {
        ShowStatus("Replay recording is not available");
    }
}

void Gui::SetPaused(const bool paused)
{
    if (paused)
    {
        _emulator.Pause();
    }
    else
    {
        _emulator.Resume();
    }

    UpdateActions();
}

void Gui::TogglePause()
{
    SetPaused(!_emulator.IsPaused());
}

void Gui::SetRealSpeed(const bool enabled)
{
    _emulator.SetSpeedRegulated(enabled);
    _settings->SetBool("speed_regulated", enabled);
    UpdateActions();
}

void Gui::ToggleRealSpeed()
{
    SetRealSpeed(!_emulator.IsSpeedRegulated());
}

void Gui::ToggleDiskPanel()
{
    _showDiskPanel = !_showDiskPanel;

    if (_diskPanel != nullptr)
    {
        gtk_widget_set_visible(_diskPanel, _showDiskPanel);
    }

    UpdateActions();
}

void Gui::SetJoystickEnabled(const bool /*enabled*/)
{
    // Joystick is temporarily hidden/disabled until the feature is reliable.
    _settings->SetBool("joystick_enabled", false);
    _emulator.SetJoystickEnabled(false);
    UpdateActions();
    SyncPreferences();
}

void Gui::ToggleJoystick()
{
    SetJoystickEnabled(false);
}

void Gui::SetJoystickReadout(
    const std::uint8_t x,
    const std::uint8_t y,
    const bool fire
) noexcept
{
    _joystickReadoutX = x;
    _joystickReadoutY = y;
    _joystickReadoutFire = fire;
}

void Gui::ToggleOnScreenKeyboard()
{
    _showKeyboardPanel = !_showKeyboardPanel;

    if (_showKeyboardPanel)
    {
        ToggleChildWindow(_keyboardWindow, _showKeyboardPanel, true);
    }
    else
    {
        ResetOnScreenKeyboardModifiers();
        ToggleChildWindow(_keyboardWindow, _showKeyboardPanel, false);
    }

    UpdateActions();
}

void Gui::SetOnScreenKeyboardModel(const OnScreenKeyboardModel model)
{
    if (ParseOnScreenKeyboardModel(_settings->GetString("onscreen_keyboard_model")) == model)
    {
        return;
    }

    // A key that disappears from the layout must not stay latched in the machine.
    ResetOnScreenKeyboardModifiers();
    _settings->SetString(
        "onscreen_keyboard_model",
        OnScreenKeyboardModelName(model)
    );

    if (_keyboardModelDrop != nullptr && !_updatingControls)
    {
        _updatingControls = true;
        SetSelectedIndex(_keyboardModelDrop, static_cast<int>(model) - 1);
        _updatingControls = false;
    }

    RebuildOnScreenKeyboard();
}

void Gui::SetOnScreenKeyboardSize(const OnScreenKeyboardSize size)
{
    if (ParseOnScreenKeyboardSize(_settings->GetString("onscreen_keyboard_size")) == size)
    {
        return;
    }

    _settings->SetString("onscreen_keyboard_size", OnScreenKeyboardSizeName(size));

    if (_keyboardSizeDrop != nullptr && !_updatingControls)
    {
        _updatingControls = true;
        SetSelectedIndex(_keyboardSizeDrop, static_cast<int>(size));
        _updatingControls = false;
    }

    RebuildOnScreenKeyboard();
}

void Gui::ResetOnScreenKeyboardModifiers(const bool updateLabels)
{
    if (!_injectVirtualKey)
    {
        _latchedVirtualKeys.clear();
        if (updateLabels)
        {
            UpdateOnScreenButtonLabels();
        }
        return;
    }

    for (const CompucolorIIKey key : _latchedVirtualKeys)
    {
        _injectVirtualKey(LatchSourceBase + static_cast<std::uint32_t>(key), key, false);
    }

    _latchedVirtualKeys.clear();
    if (updateLabels)
    {
        UpdateOnScreenButtonLabels();
    }
}

void Gui::ToggleTraceRecording()
{
    _debugRecording = !_debugRecording;

    if (_debugHub)
    {
        _debugHub->SetEnabled(_debugRecording);
    }

    if (_debug)
    {
        _debug->SetEnabled(_debugRecording);
    }

    UpdateActions();
}

void Gui::ClearTraces()
{
    if (_debug)
    {
        _debug->Clear();
    }
}

void Gui::ToggleCpuDebug()
{
    ToggleChildWindow(_cpuWindow, _showCpuDebug, !_showCpuDebug);
    UpdateActions();
}

void Gui::ShowPreferences()
{
    if (_preferencesWindow != nullptr)
    {
        gtk_window_present(_preferencesWindow);
    }
}

void Gui::ShowKeyboardHelp()
{
    if (_helpWindow != nullptr)
    {
        gtk_window_present(_helpWindow);
    }
}

void Gui::ShowAbout()
{
    if (_aboutWindow != nullptr)
    {
        gtk_window_present(_aboutWindow);
    }
}

void Gui::SaveState(const std::string& path)
{
    try
    {
        _emulator.SaveState(path);

        const fs::path target(path);
        _settings->SetString("state_path", target.string());

        if (target.has_parent_path())
        {
            _settings->SetString("last_disk_dir", target.parent_path().string());
        }

        ShowStatus("Saved emulator state to " + target.filename().string());
    }
    catch (const std::exception& error)
    {
        ReportError(std::string("Unable to save state: ") + error.what());
    }
}

void Gui::LoadState(const std::string& path)
{
    try
    {
        _emulator.LoadState(path);

        const fs::path target(path);
        _settings->SetString("state_path", target.string());

        if (target.has_parent_path())
        {
            _settings->SetString("last_disk_dir", target.parent_path().string());
        }

        ShowStatus("Loaded emulator state from " + target.filename().string());
    }
    catch (const std::exception& error)
    {
        ReportError(std::string("Unable to load state: ") + error.what());
    }
}

void Gui::ToggleMenu()
{
    _menuVisible = !_menuVisible;

    if (_menuBar != nullptr)
    {
        gtk_widget_set_visible(_menuBar, _menuVisible);
    }

    if (_statusLabel != nullptr)
    {
        gtk_widget_set_visible(_statusLabel, _menuVisible);
    }

    if (!_menuVisible)
    {
        if (_statusTimeout != 0)
        {
            g_source_remove(_statusTimeout);
            _statusTimeout = 0;
        }

        if (_statusLabel != nullptr)
        {
            gtk_label_set_text(GTK_LABEL(_statusLabel), "");
        }

        FocusDisplay();
    }

    UpdateActions();
}

bool Gui::ConsumeWindowChange()
{
    const bool changed = _windowChanged;
    _windowChanged = false;

    return changed;
}

void Gui::RequestQuit()
{
    GuardUnsaved({0, 1}, [this] {
        if (_quit)
        {
            _quit();
        }
    });
}

void Gui::SaveScreenshot()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);

    std::ostringstream name;
    name << "cc2-" << std::put_time(&local, "%Y%m%d-%H%M%S") << ".png";

    const fs::path directory = fs::path(Settings::DefaultPath()).parent_path() / "screenshots";

    std::error_code error;
    fs::create_directories(directory, error);

    const fs::path target = directory / name.str();

    if (_display->SaveScreenshot(target.string()))
    {
        ShowStatus("Saved " + target.string());
    }
    else
    {
        ReportError("Unable to save the screenshot to " + target.string());
    }
}

bool Gui::WantsKeyboard() const
{
    const std::array<GtkWindow*, 9> windows = {
        GTK_WINDOW(_window),
        _keyboardWindow,
        _preferencesWindow,
        _helpWindow,
        _aboutWindow,
        _cpuWindow,
        _memoryWindow,
        _portsWindow,
        _traceWindow
    };

    for (GtkWindow* window : windows)
    {
        if (window == nullptr || !gtk_widget_get_visible(GTK_WIDGET(window)))
        {
            continue;
        }

        GtkWidget* focus = gtk_root_get_focus(GTK_ROOT(window));

        if (focus != nullptr &&
            (GTK_IS_EDITABLE(focus) || GTK_IS_TEXT_VIEW(focus)))
        {
            return true;
        }
    }

    return false;
}

bool Gui::WantsMouse() const
{
    return false;
}

void Gui::FocusDisplay()
{
    GtkWidget* widget = _display->GetWidget();

    if (widget != nullptr)
    {
        gtk_widget_grab_focus(widget);
    }
}

void Gui::AddAction(const char* name, std::function<void()> handler)
{
    auto* data = new ActionData{};
    data->self = this;
    data->handler = std::move(handler);

    GSimpleAction* action = g_simple_action_new(name, nullptr);
    g_object_set_data_full(
        G_OBJECT(action),
        "cc2-action-data",
        data,
        DestroyActionData
    );
    g_signal_connect(action, "activate", G_CALLBACK(OnActionActivated), this);
    g_action_map_add_action(G_ACTION_MAP(_actionGroup), G_ACTION(action));
    g_object_unref(action);
}

void Gui::AddToggleAction(
    const char* name,
    const bool initial,
    std::function<void(bool)> handler
)
{
    auto* data = new ActionData{};
    data->self = this;
    data->stateful = true;
    data->toggle = std::move(handler);

    GSimpleAction* action = g_simple_action_new_stateful(
        name,
        nullptr,
        g_variant_new_boolean(initial)
    );
    g_object_set_data_full(
        G_OBJECT(action),
        "cc2-action-data",
        data,
        DestroyActionData
    );
    g_signal_connect(action, "activate", G_CALLBACK(OnActionActivated), this);
    g_signal_connect(action, "change-state", G_CALLBACK(OnActionChangeState), this);
    g_action_map_add_action(G_ACTION_MAP(_actionGroup), G_ACTION(action));
    g_object_unref(action);
}

void Gui::AddScaleAction(const int initial)
{
    auto* data = new ActionData{};
    data->self = this;
    data->stateful = true;
    data->scale = true;

    GSimpleAction* action = g_simple_action_new_stateful(
        "window-scale",
        G_VARIANT_TYPE_INT32,
        g_variant_new_int32(initial)
    );
    g_object_set_data_full(
        G_OBJECT(action),
        "cc2-action-data",
        data,
        DestroyActionData
    );
    g_signal_connect(action, "activate", G_CALLBACK(OnActionActivated), this);
    g_signal_connect(action, "change-state", G_CALLBACK(OnActionChangeState), this);
    g_action_map_add_action(G_ACTION_MAP(_actionGroup), G_ACTION(action));
    g_object_unref(action);
}

void Gui::OnActionActivated(
    GSimpleAction* action,
    GVariant* parameter,
    gpointer userData
)
{
    auto* self = static_cast<Gui*>(userData);
    self->DispatchAction(g_action_get_name(G_ACTION(action)), parameter, action);
}

void Gui::OnActionChangeState(
    GSimpleAction* action,
    GVariant* parameter,
    gpointer userData
)
{
    auto* self = static_cast<Gui*>(userData);
    self->DispatchChangeState(g_action_get_name(G_ACTION(action)), parameter, action);
}

void Gui::DispatchAction(
    const char* name,
    GVariant* parameter,
    GSimpleAction* action
)
{
    ActionData* data = GetActionData(action);

    if (data == nullptr)
    {
        return;
    }

    if (data->scale)
    {
        if (parameter != nullptr && g_variant_is_of_type(parameter, G_VARIANT_TYPE_INT32))
        {
            const int scale = g_variant_get_int32(parameter);
            SetScale(scale);
            SetScaleState(scale);
        }

        return;
    }

    if (data->stateful && data->toggle)
    {
        GVariant* state = g_action_get_state(G_ACTION(action));
        const bool current = state != nullptr && g_variant_get_boolean(state);

        if (state != nullptr)
        {
            g_variant_unref(state);
        }

        const bool next = !current;
        g_simple_action_set_state(action, g_variant_new_boolean(next));
        data->toggle(next);
        return;
    }

    if (data->handler)
    {
        data->handler();
    }
}

void Gui::DispatchChangeState(
    const char* name,
    GVariant* parameter,
    GSimpleAction* action
)
{
    (void)name;

    ActionData* data = GetActionData(action);

    if (data == nullptr || parameter == nullptr)
    {
        return;
    }

    if (data->scale && g_variant_is_of_type(parameter, G_VARIANT_TYPE_INT32))
    {
        const int scale = g_variant_get_int32(parameter);
        g_simple_action_set_state(action, g_variant_new_int32(scale));
        SetScale(scale);
        return;
    }

    if (data->stateful && data->toggle &&
        g_variant_is_of_type(parameter, G_VARIANT_TYPE_BOOLEAN))
    {
        const bool value = g_variant_get_boolean(parameter);
        g_simple_action_set_state(action, g_variant_new_boolean(value));
        data->toggle(value);
    }
}

void Gui::SetToggleState(const char* name, const bool value)
{
    if (_actionGroup == nullptr)
    {
        return;
    }

    GAction* action = g_action_map_lookup_action(G_ACTION_MAP(_actionGroup), name);

    if (action != nullptr && G_IS_SIMPLE_ACTION(action))
    {
        g_simple_action_set_state(
            G_SIMPLE_ACTION(action),
            g_variant_new_boolean(value)
        );
    }
}

void Gui::SetActionEnabled(const char* name, const bool enabled)
{
    if (_actionGroup == nullptr)
    {
        return;
    }

    GAction* action = g_action_map_lookup_action(G_ACTION_MAP(_actionGroup), name);

    if (action != nullptr && G_IS_SIMPLE_ACTION(action))
    {
        g_simple_action_set_enabled(G_SIMPLE_ACTION(action), enabled);
    }
}

void Gui::SetScaleState(const int scale)
{
    if (_actionGroup == nullptr)
    {
        return;
    }

    GAction* action = g_action_map_lookup_action(
        G_ACTION_MAP(_actionGroup),
        "window-scale"
    );

    if (action != nullptr && G_IS_SIMPLE_ACTION(action))
    {
        g_simple_action_set_state(
            G_SIMPLE_ACTION(action),
            g_variant_new_int32(scale)
        );
    }
}

void Gui::UpdateActions()
{
    if (!_ready || _actionGroup == nullptr)
    {
        return;
    }

    SetToggleState("pause", _emulator.IsPaused());
    SetToggleState("real-speed", _emulator.IsSpeedRegulated());
    SetToggleState("sound", _settings->GetBool("sound_enabled"));
    SetToggleState("fullscreen", _settings->GetBool("fullscreen"));
    SetToggleState("smooth", _settings->GetBool("smooth_scaling"));
    SetToggleState("crt", _settings->GetBool("crt_effects"));
    SetToggleState("record-trace", _debugRecording);
    SetToggleState("cpu-debug", _showCpuDebug);
    SetToggleState("memory-debug", _showMemoryDebug);
    SetToggleState("port-debug", _showPortDebug);
    SetToggleState("trace-debug", _showTraceDebug);
    SetToggleState("tms-debug", _showTms5501Debug);
    SetToggleState("smc-debug", _showSmc5027Debug);
    SetToggleState("replay-debug", _showReplayStatus);
    SetToggleState("disk-panel", _showDiskPanel);
    SetToggleState("onscreen-keyboard", _showKeyboardPanel);

    SetScaleState(std::clamp(_settings->GetInt("window_scale"), 1, 8));

    SetActionEnabled("start-replay", !_replayRecording && static_cast<bool>(_startReplayRecording));
    SetActionEnabled("stop-replay", _replayRecording && static_cast<bool>(_stopReplayRecording));

    for (int drive = 0; drive < 2; drive++)
    {
        const auto floppy = _emulator.GetFloppy(drive);
        const bool mounted = floppy && floppy->IsMounted();

        const char* names[4] = {
            drive == 0 ? "eject-a" : "eject-b",
            drive == 0 ? "save-a" : "save-b",
            drive == 0 ? "save-as-a" : "save-as-b",
            nullptr
        };

        for (const char* name : names)
        {
            if (name != nullptr)
            {
                SetActionEnabled(name, mounted);
            }
        }
    }
}

void Gui::BuildMenu()
{
    const int scale = std::clamp(_settings->GetInt("window_scale"), 1, 8);

    AddAction("quit", [this] { RequestQuit(); });
    AddAction("save-state", [this] { OpenSaveStateBrowser(); });
    AddAction("load-state", [this] { OpenLoadStateBrowser(); });
    AddAction("start-replay", [this] { ToggleReplayRecording(); });
    AddAction("stop-replay", [this] { ToggleReplayRecording(); });
    AddAction("screenshot", [this] { SaveScreenshot(); });

    for (int drive = 0; drive < 2; drive++)
    {
        const char* mount = drive == 0 ? "mount-a" : "mount-b";
        const char* eject = drive == 0 ? "eject-a" : "eject-b";
        const char* save = drive == 0 ? "save-a" : "save-b";
        const char* saveAs = drive == 0 ? "save-as-a" : "save-as-b";

        AddAction(mount, [this, drive] {
            GuardUnsaved({drive}, [this, drive] {
                OpenBrowser(BrowserMode::Mount, drive);
            });
        });

        AddAction(eject, [this, drive] {
            GuardUnsaved({drive}, [this, drive] { EjectDisk(drive); });
        });

        AddAction(save, [this, drive] { SaveDisk(drive); });

        AddAction(saveAs, [this, drive] {
            GuardUnsaved({drive}, [this, drive] {
                OpenBrowser(BrowserMode::SaveAs, drive);
            });
        });
    }

    AddAction("reset", [this] { _emulator.Reset(false); });
    AddAction("hard-reset", [this] { _emulator.Reset(true); });
    AddToggleAction("pause", _emulator.IsPaused(), [this](const bool paused) {
        SetPaused(paused);
    });
    AddToggleAction("real-speed", _emulator.IsSpeedRegulated(), [this](const bool enabled) {
        SetRealSpeed(enabled);
    });

    AddToggleAction("record-trace", _debugRecording, [this](const bool) {
        ToggleTraceRecording();
    });

    auto addDebugToggle = [this](
        const char* name,
        bool& flag,
        GtkWindow*& window
    ) {
        (void)window;
        AddToggleAction(name, flag, [this, &flag, name](const bool enabled) {
            flag = enabled;

            if (std::strcmp(name, "cpu-debug") == 0)
            {
                gtk_widget_set_visible(GTK_WIDGET(_cpuWindow), enabled);
            }
            else if (std::strcmp(name, "memory-debug") == 0)
            {
                gtk_widget_set_visible(GTK_WIDGET(_memoryWindow), enabled);
            }
            else if (std::strcmp(name, "port-debug") == 0)
            {
                gtk_widget_set_visible(GTK_WIDGET(_portsWindow), enabled);
            }
            else if (std::strcmp(name, "trace-debug") == 0)
            {
                gtk_widget_set_visible(GTK_WIDGET(_traceWindow), enabled);
            }
            else if (std::strcmp(name, "tms-debug") == 0)
            {
                gtk_widget_set_visible(GTK_WIDGET(_tmsWindow), enabled);
            }
            else if (std::strcmp(name, "smc-debug") == 0)
            {
                gtk_widget_set_visible(GTK_WIDGET(_smcWindow), enabled);
            }
            else if (std::strcmp(name, "replay-debug") == 0)
            {
                gtk_widget_set_visible(GTK_WIDGET(_replayWindow), enabled);
            }
        });
    };

    addDebugToggle("cpu-debug", _showCpuDebug, _cpuWindow);
    addDebugToggle("memory-debug", _showMemoryDebug, _memoryWindow);
    addDebugToggle("port-debug", _showPortDebug, _portsWindow);
    addDebugToggle("trace-debug", _showTraceDebug, _traceWindow);
    addDebugToggle("tms-debug", _showTms5501Debug, _tmsWindow);
    addDebugToggle("smc-debug", _showSmc5027Debug, _smcWindow);
    addDebugToggle("replay-debug", _showReplayStatus, _replayWindow);

    AddAction("clear-traces", [this] { ClearTraces(); });

    AddToggleAction("sound", _settings->GetBool("sound_enabled"), [this](const bool enabled) {
        SetSoundEnabled(enabled);
    });

    for (const int volume : {0, 25, 50, 75, 100})
    {
        const std::string name = "sound-volume-" + std::to_string(volume);
        AddAction(name.c_str(), [this, volume] { SetSoundVolume(volume); });
    }

    AddScaleAction(scale);
    AddToggleAction("fullscreen", _settings->GetBool("fullscreen"), [this](const bool enabled) {
        SetFullscreen(enabled);
    });
    AddToggleAction("smooth", _settings->GetBool("smooth_scaling"), [this](const bool enabled) {
        SetSmooth(enabled);
    });
    AddToggleAction("crt", _settings->GetBool("crt_effects"), [this](const bool) {
        ToggleCrtEffects();
    });
    AddToggleAction("disk-panel", _showDiskPanel, [this](const bool) {
        ToggleDiskPanel();
    });
    AddToggleAction("onscreen-keyboard", _showKeyboardPanel, [this](const bool) {
        ToggleOnScreenKeyboard();
    });
    AddAction("toggle-menu", [this] { ToggleMenu(); });
    AddAction("preferences", [this] { ShowPreferences(); });
    AddAction("keyboard-help", [this] { ShowKeyboardHelp(); });
    AddAction("about", [this] { ShowAbout(); });

    GMenu* menu = g_menu_new();
    auto appendSection = [](GMenu* parent, const char* title, GMenu* section) {
        g_menu_append_section(parent, title, G_MENU_MODEL(section));
        g_object_unref(section);
    };

    GMenu* file = g_menu_new();
    GMenu* state = g_menu_new();
    g_menu_append(state, "Save State...", "win.save-state");
    g_menu_append(state, "Load State...", "win.load-state");
    appendSection(file, "State", state);

    GMenu* replay = g_menu_new();
    g_menu_append(replay, "Start Replay Recording...", "win.start-replay");
    g_menu_append(replay, "Stop Replay Recording", "win.stop-replay");
    appendSection(file, "Replay", replay);

    for (int drive = 0; drive < 2; drive++)
    {
        const char* label = DriveLabel(drive);
        GMenu* disk = g_menu_new();
        const std::string mount = std::string("Mount Disk ") + label + "...";
        const std::string eject = std::string("Eject Disk ") + label;
        const std::string save = std::string("Save Disk ") + label;
        const std::string saveAs = std::string("Save Disk ") + label + " As...";

        g_menu_append(disk, mount.c_str(), drive == 0 ? "win.mount-a" : "win.mount-b");
        g_menu_append(disk, eject.c_str(), drive == 0 ? "win.eject-a" : "win.eject-b");
        g_menu_append(disk, save.c_str(), drive == 0 ? "win.save-a" : "win.save-b");
        g_menu_append(disk, saveAs.c_str(), drive == 0 ? "win.save-as-a" : "win.save-as-b");

        const std::string sectionTitle = std::string("Drive ") + label;
        appendSection(file, sectionTitle.c_str(), disk);
    }

    GMenu* capture = g_menu_new();
    g_menu_append(capture, "Save Screenshot", "win.screenshot");
    appendSection(file, "Capture", capture);

    GMenu* application = g_menu_new();
    g_menu_append(application, "Quit", "win.quit");
    appendSection(file, "Application", application);
    g_menu_append_submenu(menu, "File", G_MENU_MODEL(file));
    g_object_unref(file);

    GMenu* machine = g_menu_new();
    GMenu* reset = g_menu_new();
    g_menu_append(reset, "Reset", "win.reset");
    g_menu_append(reset, "Hard Reset", "win.hard-reset");
    appendSection(machine, "Reset", reset);

    GMenu* execution = g_menu_new();
    g_menu_append(execution, "Pause", "win.pause");
    g_menu_append(execution, "Real Speed", "win.real-speed");
    appendSection(machine, "Execution", execution);
    g_menu_append_submenu(menu, "Machine", G_MENU_MODEL(machine));
    g_object_unref(machine);

    GMenu* debug = g_menu_new();
    GMenu* recording = g_menu_new();
    g_menu_append(recording, "Record trace", "win.record-trace");
    appendSection(debug, "Recording", recording);

    GMenu* windows = g_menu_new();
    g_menu_append(windows, "CPU", "win.cpu-debug");
    g_menu_append(windows, "Memory", "win.memory-debug");
    g_menu_append(windows, "Ports", "win.port-debug");
    g_menu_append(windows, "Trace", "win.trace-debug");
    g_menu_append(windows, "TMS5501", "win.tms-debug");
    g_menu_append(windows, "SMC5027", "win.smc-debug");
    g_menu_append(windows, "Replay Status", "win.replay-debug");
    appendSection(debug, "Windows", windows);

    GMenu* traceActions = g_menu_new();
    g_menu_append(traceActions, "Clear traces", "win.clear-traces");
    appendSection(debug, "Trace buffers", traceActions);
    g_menu_append_submenu(menu, "Debug", G_MENU_MODEL(debug));
    g_object_unref(debug);

    GMenu* sound = g_menu_new();
    g_menu_append(sound, "Enable Sound", "win.sound");
    GMenu* volume = g_menu_new();
    g_menu_append(volume, "0%", "win.sound-volume-0");
    g_menu_append(volume, "25%", "win.sound-volume-25");
    g_menu_append(volume, "50%", "win.sound-volume-50");
    g_menu_append(volume, "75%", "win.sound-volume-75");
    g_menu_append(volume, "100%", "win.sound-volume-100");
    g_menu_append_submenu(sound, "Volume", G_MENU_MODEL(volume));
    g_object_unref(volume);
    g_menu_append_submenu(menu, "Sound", G_MENU_MODEL(sound));
    g_object_unref(sound);

    GMenu* view = g_menu_new();
    GMenu* windowOptions = g_menu_new();

    for (int option = 1; option <= 4; option++)
    {
        const std::string label = std::to_string(option) + "x";
        GMenuItem* item = g_menu_item_new(label.c_str(), nullptr);
        g_menu_item_set_action_and_target(
            item,
            "win.window-scale",
            "i",
            option
        );
        g_menu_item_set_attribute(item, "role", "s", "radio");
        g_menu_append_item(windowOptions, item);
        g_object_unref(item);
    }

    g_menu_append(windowOptions, "Fullscreen", "win.fullscreen");
    g_menu_append(windowOptions, "Smooth Scaling", "win.smooth");
    g_menu_append(windowOptions, "CRT Effects", "win.crt");
    appendSection(view, "Window", windowOptions);

    GMenu* panels = g_menu_new();
    g_menu_append(panels, "Disk Panel", "win.disk-panel");
    g_menu_append(panels, "On-screen Keyboard", "win.onscreen-keyboard");
    g_menu_append(panels, "Hide Menu", "win.toggle-menu");
    appendSection(view, "Panels", panels);
    g_menu_append_submenu(menu, "View", G_MENU_MODEL(view));
    g_object_unref(view);

    GMenu* settings = g_menu_new();
    g_menu_append(settings, "Preferences...", "win.preferences");
    g_menu_append_submenu(menu, "Settings", G_MENU_MODEL(settings));
    g_object_unref(settings);

    GMenu* help = g_menu_new();
    g_menu_append(help, "Keyboard", "win.keyboard-help");
    g_menu_append(help, "About", "win.about");
    g_menu_append_submenu(menu, "Help", G_MENU_MODEL(help));
    g_object_unref(help);

    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget* bar = gtk_popover_menu_bar_new_from_model(G_MENU_MODEL(menu));
    g_object_unref(menu);
    gtk_box_append(GTK_BOX(header), bar);

    _chipsLabel = gtk_label_new("");
    gtk_widget_set_hexpand(_chipsLabel, TRUE);
    gtk_widget_set_halign(_chipsLabel, GTK_ALIGN_END);
    gtk_widget_set_margin_end(_chipsLabel, 10);
    gtk_box_append(GTK_BOX(header), _chipsLabel);

    _menuBar = header;
    gtk_box_append(GTK_BOX(_contentBox), header);
    WatchMenuPopovers(bar);
}

void Gui::BuildMainContent()
{
    GtkWidget* display = _display->GetWidget();
    gtk_widget_set_vexpand(display, TRUE);
    gtk_box_append(GTK_BOX(_contentBox), display);

    _statusLabel = gtk_label_new("");
    gtk_widget_set_halign(_statusLabel, GTK_ALIGN_START);
    gtk_widget_set_margin_start(_statusLabel, 8);
    gtk_widget_set_margin_end(_statusLabel, 8);
    gtk_widget_set_margin_top(_statusLabel, 2);
    gtk_widget_set_margin_bottom(_statusLabel, 2);
    gtk_box_append(GTK_BOX(_contentBox), _statusLabel);
}

void Gui::BuildDiskPanel()
{
    _diskPanel = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_start(_diskPanel, 8);
    gtk_widget_set_margin_end(_diskPanel, 8);
    gtk_widget_set_margin_top(_diskPanel, 4);
    gtk_widget_set_margin_bottom(_diskPanel, 4);
    gtk_widget_set_visible(_diskPanel, FALSE);

    for (int drive = 0; drive < 2; drive++)
    {
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        const std::string driveLabel = std::string("Drive ") + DriveLabel(drive) + ":";
        gtk_box_append(GTK_BOX(box), MakeLabel(driveLabel.c_str()));

        _diskNameLabels[drive] = gtk_label_new("(empty)");
        gtk_widget_set_hexpand(_diskNameLabels[drive], TRUE);
        gtk_widget_set_halign(_diskNameLabels[drive], GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(_diskNameLabels[drive]), PANGO_ELLIPSIZE_MIDDLE);
        gtk_widget_set_size_request(_diskNameLabels[drive], 130, -1);
        gtk_box_append(GTK_BOX(box), _diskNameLabels[drive]);

        auto addButton = [this, box, drive](
            const char* label,
            const char* action,
            GtkWidget*& field
        ) {
            GtkWidget* button = gtk_button_new_with_label(label);
            g_object_set_data(G_OBJECT(button), "cc2-drive", GINT_TO_POINTER(drive));
            g_object_set_data(G_OBJECT(button), "cc2-action", const_cast<char*>(action));
            g_signal_connect(button, "clicked", G_CALLBACK(OnDiskControlClicked), this);
            gtk_box_append(GTK_BOX(box), button);
            field = button;
        };

        GtkWidget* mountButton = nullptr;
        addButton("Mount...", "mount", mountButton);
        (void)mountButton;
        addButton("Eject", "eject", _ejectButtons[drive]);
        addButton("Save", "save", _saveButtons[drive]);
        addButton("Save As...", "save-as", _saveAsButtons[drive]);

        gtk_box_append(GTK_BOX(_diskPanel), box);

        if (drive == 0)
        {
            gtk_box_append(
                GTK_BOX(_diskPanel),
                gtk_separator_new(GTK_ORIENTATION_VERTICAL)
            );
        }
    }

    gtk_box_append(GTK_BOX(_contentBox), _diskPanel);
}

GtkWindow* Gui::CreateWindow(
    const char* title,
    const int width,
    const int height,
    GtkWidget* content
)
{
    GtkWindow* window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(window, title);
    gtk_window_set_default_size(window, width, height);
    gtk_window_set_transient_for(window, GTK_WINDOW(_window));
    gtk_window_set_destroy_with_parent(window, TRUE);
    gtk_window_set_hide_on_close(window, TRUE);
    gtk_window_set_child(window, content);
    g_signal_connect(window, "close-request", G_CALLBACK(OnChildWindowClose), this);

    return window;
}

gboolean Gui::OnChildWindowClose(GtkWindow* window, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self->_keyboardWindow == window)
    {
        self->_showKeyboardPanel = false;
        self->ResetOnScreenKeyboardModifiers();
    }

    gtk_widget_set_visible(GTK_WIDGET(window), FALSE);
    self->UpdateActions();

    return TRUE;
}

gboolean Gui::OnStatusTimeout(gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self != nullptr)
    {
        self->_statusTimeout = 0;

        if (self->_statusLabel != nullptr)
        {
            gtk_label_set_text(GTK_LABEL(self->_statusLabel), "");
        }
    }

    return G_SOURCE_REMOVE;
}

void Gui::WatchMenuPopovers(GtkWidget* widget)
{
    if (GTK_IS_POPOVER(widget))
    {
        g_signal_connect(
            widget,
            "closed",
            G_CALLBACK(OnMenuPopoverClosed),
            this
        );
    }

    for (GtkWidget* child = gtk_widget_get_first_child(widget);
         child != nullptr;
         child = gtk_widget_get_next_sibling(child))
    {
        WatchMenuPopovers(child);
    }
}

void Gui::OnMenuPopoverClosed(GtkPopover* popover, gpointer userData)
{
    (void)popover;
    auto* self = static_cast<Gui*>(userData);
    if (self != nullptr && self->_ready && self->_menuFocusRestoreIdle == 0)
    {
        self->_menuFocusRestoreIdle = g_idle_add(OnMenuFocusRestore, self);
    }
}

gboolean Gui::OnMenuFocusRestore(gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr)
    {
        return G_SOURCE_REMOVE;
    }

    self->_menuFocusRestoreIdle = 0;

    if (!self->_ready || !self->_menuVisible || self->_window == nullptr ||
        !gtk_window_is_active(GTK_WINDOW(self->_window)))
    {
        return G_SOURCE_REMOVE;
    }

    GtkWidget* focus = gtk_root_get_focus(GTK_ROOT(self->_window));
    for (GtkWidget* ancestor = focus;
         ancestor != nullptr;
         ancestor = gtk_widget_get_parent(ancestor))
    {
        if (ancestor == self->_menuBar)
        {
            self->FocusDisplay();
            break;
        }
    }

    return G_SOURCE_REMOVE;
}

void Gui::ShowStatus(const std::string& message)
{
    if (_statusLabel == nullptr)
    {
        return;
    }

    gtk_label_set_text(GTK_LABEL(_statusLabel), message.c_str());

    if (_statusTimeout != 0)
    {
        g_source_remove(_statusTimeout);
    }

    _statusTimeout = g_timeout_add(3000, OnStatusTimeout, this);
}

void Gui::Update()
{
    if (!_ready)
    {
        return;
    }

    _showCpuDebug = _cpuWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_cpuWindow));
    _showMemoryDebug = _memoryWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_memoryWindow));
    _showPortDebug = _portsWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_portsWindow));
    _showTraceDebug = _traceWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_traceWindow));
    _showTms5501Debug = _tmsWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_tmsWindow));
    _showSmc5027Debug = _smcWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_smcWindow));
    _showReplayStatus = _replayWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_replayWindow));
    _showKeyboardPanel = _keyboardWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_keyboardWindow));

    UpdateActions();
    UpdateStatusChips();
    UpdateDiskPanel();
    UpdateDebugWindows();

    if (_keyboardWindow != nullptr && gtk_widget_get_visible(GTK_WIDGET(_keyboardWindow)))
    {
        UpdateOnScreenButtonLabels();
    }
}

void Gui::UpdateStatusChips()
{
    if (_chipsLabel == nullptr)
    {
        return;
    }

    std::vector<std::string> chips;

    if (_emulator.IsPaused())
    {
        chips.emplace_back("PAUSED");
    }

    if (!_emulator.IsSpeedRegulated())
    {
        chips.emplace_back("UNREGULATED");
    }

    if (!_settings->GetBool("sound_enabled"))
    {
        chips.emplace_back("SOUND OFF");
    }

    if (_replayRecording)
    {
        chips.emplace_back("REC");
    }

    if (_replayProgress.active)
    {
        chips.emplace_back("REPLAY");
    }

    for (int drive = 0; drive < 2; drive++)
    {
        if (IsModified(drive))
        {
            chips.emplace_back(std::string("DISK ") + DriveLabel(drive) + " *");
        }
    }

    const std::string text = MakeChipText(chips);
    gtk_label_set_text(GTK_LABEL(_chipsLabel), text.c_str());
}

void Gui::UpdateDiskPanel()
{
    for (int drive = 0; drive < 2; drive++)
    {
        const auto floppy = _emulator.GetFloppy(drive);
        const bool mounted = floppy && floppy->IsMounted();

        if (_diskNameLabels[drive] != nullptr)
        {
            std::string name = "(empty)";

            if (mounted)
            {
                name = fs::path(floppy->GetMountedPath()).filename().string();

                if (floppy->IsModified())
                {
                    name += " *";
                }
            }

            gtk_label_set_text(GTK_LABEL(_diskNameLabels[drive]), name.c_str());
        }

        GtkWidget* buttons[3] = {
            _ejectButtons[drive],
            _saveButtons[drive],
            _saveAsButtons[drive]
        };

        for (GtkWidget* button : buttons)
        {
            if (button != nullptr)
            {
                gtk_widget_set_sensitive(button, mounted);
            }
        }
    }
}

void Gui::ToggleChildWindow(GtkWindow* window, bool& flag, const bool visible)
{
    flag = visible;

    if (window != nullptr)
    {
        gtk_widget_set_visible(GTK_WIDGET(window), visible);

        if (visible)
        {
            gtk_window_present(window);
        }
    }
}

GtkWidget* Gui::MakeDropDown(
    std::initializer_list<const char*> labels,
    const int selected
)
{
    std::vector<const char*> strings;

    for (const char* label : labels)
    {
        strings.push_back(label);
    }

    strings.push_back(nullptr);

    GtkWidget* drop = gtk_drop_down_new_from_strings(strings.data());
    SetSelectedIndex(drop, selected);

    return drop;
}

int Gui::SelectedIndex(GtkWidget* dropDown)
{
    if (dropDown == nullptr || !GTK_IS_DROP_DOWN(dropDown))
    {
        return 0;
    }

    const guint selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(dropDown));

    return selected == GTK_INVALID_LIST_POSITION ? 0 : static_cast<int>(selected);
}

void Gui::SetSelectedIndex(GtkWidget* dropDown, const int index)
{
    if (dropDown != nullptr && GTK_IS_DROP_DOWN(dropDown))
    {
        gtk_drop_down_set_selected(
            GTK_DROP_DOWN(dropDown),
            static_cast<guint>(std::max(index, 0))
        );
    }
}

void Gui::BuildKeyboardWindow()
{
    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(content, 10);
    gtk_widget_set_margin_end(content, 10);
    gtk_widget_set_margin_top(content, 10);
    gtk_widget_set_margin_bottom(content, 10);

    GtkWidget* controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(controls), MakeLabel("Model"));
    _keyboardModelDrop = MakeDropDown(
        {"Basic", "Enhanced", "Deluxe"},
        static_cast<int>(ParseOnScreenKeyboardModel(
            _settings->GetString("onscreen_keyboard_model")
        )) - 1
    );
    g_signal_connect(
        _keyboardModelDrop,
        "notify::selected",
        G_CALLBACK(OnKeyboardLayoutChanged),
        this
    );
    gtk_box_append(GTK_BOX(controls), _keyboardModelDrop);

    gtk_box_append(GTK_BOX(controls), MakeLabel("Size"));
    _keyboardSizeDrop = MakeDropDown(
        {"Small", "Medium", "Large"},
        static_cast<int>(ParseOnScreenKeyboardSize(
            _settings->GetString("onscreen_keyboard_size")
        ))
    );
    g_signal_connect(
        _keyboardSizeDrop,
        "notify::selected",
        G_CALLBACK(OnKeyboardLayoutChanged),
        this
    );
    gtk_box_append(GTK_BOX(controls), _keyboardSizeDrop);
    gtk_box_append(GTK_BOX(content), controls);

    gtk_box_append(
        GTK_BOX(content),
        MakeLabel(
            "Click a key to tap it. Latched modifiers stay down until clicked again.",
            true
        )
    );
    gtk_box_append(
        GTK_BOX(content),
        MakeLabel(
            "Clicks are injected as real emulated key events and are captured by replay recording.",
            true
        )
    );

    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(scroll),
        GTK_POLICY_AUTOMATIC,
        GTK_POLICY_AUTOMATIC
    );

    _keyboardGrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(_keyboardGrid), 3);
    gtk_grid_set_column_spacing(GTK_GRID(_keyboardGrid), 3);
    gtk_widget_set_margin_start(_keyboardGrid, 6);
    gtk_widget_set_margin_end(_keyboardGrid, 6);
    gtk_widget_set_margin_top(_keyboardGrid, 6);
    gtk_widget_set_margin_bottom(_keyboardGrid, 6);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), _keyboardGrid);
    gtk_box_append(GTK_BOX(content), scroll);

    _keyboardWindow = CreateWindow("On-screen Keyboard", 760, 560, content);
    RebuildOnScreenKeyboard();
}

void Gui::RebuildOnScreenKeyboard()
{
    if (_keyboardGrid == nullptr)
    {
        return;
    }

    GtkWidget* child = gtk_widget_get_first_child(_keyboardGrid);

    while (child != nullptr)
    {
        GtkWidget* next = gtk_widget_get_next_sibling(child);
        gtk_grid_remove(GTK_GRID(_keyboardGrid), child);
        child = next;
    }

    _onScreenButtons.clear();
    _onScreenLabels.clear();

    const auto model = ParseOnScreenKeyboardModel(
        _settings->GetString("onscreen_keyboard_model")
    );
    const auto size = ParseOnScreenKeyboardSize(
        _settings->GetString("onscreen_keyboard_size")
    );

    int columns = 8;
    int buttonWidth = 66;

    switch (size)
    {
        case OnScreenKeyboardSize::Small:
            columns = 10;
            buttonWidth = 54;
            break;

        case OnScreenKeyboardSize::Medium:
            columns = 8;
            buttonWidth = 70;
            break;

        case OnScreenKeyboardSize::Large:
            columns = 6;
            buttonWidth = 92;
            break;
    }

    int row = 0;

    for (const auto& group : OnScreenKeyRows(model))
    {
        GtkWidget* title = MakeSectionLabel(group.title);
        gtk_grid_attach(GTK_GRID(_keyboardGrid), title, 0, row, columns, 1);
        row++;

        int column = 0;

        for (const auto& entry : group.keys)
        {
            if (column == 0)
            {
                row++;
            }

            GtkWidget* button = gtk_button_new_with_label(entry.label);
            gtk_widget_set_size_request(button, buttonWidth, 30);
            gtk_widget_set_hexpand(button, TRUE);
            g_object_set_data(
                G_OBJECT(button),
                "cc2-key",
                GUINT_TO_POINTER(static_cast<guint>(entry.key))
            );
            g_signal_connect(
                button,
                "clicked",
                G_CALLBACK(OnOnScreenKeyClicked),
                this
            );
            gtk_grid_attach(
                GTK_GRID(_keyboardGrid),
                button,
                column,
                row,
                1,
                1
            );

            _onScreenButtons[entry.key] = button;
            _onScreenLabels[entry.key] = entry.label;
            column++;

            if (column == columns)
            {
                column = 0;
            }
        }

        if (column != 0)
        {
            row++;
        }
    }

    UpdateOnScreenButtonLabels();
}

void Gui::UpdateOnScreenButtonLabels()
{
    for (const auto& [key, button] : _onScreenButtons)
    {
        if (button == nullptr)
        {
            continue;
        }

        const bool latched = _latchedVirtualKeys.contains(key);
        std::string label = _onScreenLabels[key];

        if (latched)
        {
            label += " (on)";
            gtk_widget_add_css_class(button, "suggested-action");
        }
        else
        {
            gtk_widget_remove_css_class(button, "suggested-action");
        }

        gtk_button_set_label(GTK_BUTTON(button), label.c_str());
    }
}

void Gui::OnOnScreenKeyClicked(GtkButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || !self->_injectVirtualKey)
    {
        return;
    }

    const auto key = static_cast<CompucolorIIKey>(
        GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(button), "cc2-key"))
    );

    if (IsLatchedOnScreenModifier(key))
    {
        const std::uint32_t source =
            LatchSourceBase + static_cast<std::uint32_t>(key);

        if (self->_latchedVirtualKeys.contains(key))
        {
            self->_injectVirtualKey(source, key, false);
            self->_latchedVirtualKeys.erase(key);
        }
        else
        {
            self->_injectVirtualKey(source, key, true);
            self->_latchedVirtualKeys.insert(key);
        }
    }
    else
    {
        const std::uint32_t source =
            TapSourceBase + static_cast<std::uint32_t>(key);
        self->_injectVirtualKey(source, key, true);
        self->_injectVirtualKey(source, key, false);
    }

    self->UpdateOnScreenButtonLabels();
}

void Gui::OnKeyboardLayoutChanged(
    GObject* object,
    [[maybe_unused]] GParamSpec* spec,
    gpointer userData
)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || self->_updatingControls)
    {
        return;
    }

    if (object == G_OBJECT(self->_keyboardModelDrop))
    {
        const int index = SelectedIndex(self->_keyboardModelDrop);
        self->SetOnScreenKeyboardModel(
            static_cast<OnScreenKeyboardModel>(index + 1)
        );
    }
    else if (object == G_OBJECT(self->_keyboardSizeDrop))
    {
        const int index = SelectedIndex(self->_keyboardSizeDrop);
        self->SetOnScreenKeyboardSize(static_cast<OnScreenKeyboardSize>(index));
    }
}

void Gui::BuildPreferences()
{
    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(content, 14);
    gtk_widget_set_margin_end(content, 14);
    gtk_widget_set_margin_top(content, 14);
    gtk_widget_set_margin_bottom(content, 14);

    GtkWidget* stack = gtk_stack_new();
    gtk_stack_set_transition_type(
        GTK_STACK(stack),
        GTK_STACK_TRANSITION_TYPE_CROSSFADE
    );
    gtk_widget_set_vexpand(stack, TRUE);

    GtkWidget* switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(stack));
    gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(content), switcher);
    gtk_box_append(GTK_BOX(content), stack);

    GtkWidget* grid = nullptr;
    int row = 0;

    auto makePage = [&](const char* name, const char* title) {
        GtkWidget* page = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(page), 10);
        gtk_grid_set_column_spacing(GTK_GRID(page), 10);
        gtk_widget_set_margin_start(page, 12);
        gtk_widget_set_margin_end(page, 12);
        gtk_widget_set_margin_top(page, 16);
        gtk_widget_set_margin_bottom(page, 12);
        gtk_widget_set_hexpand(page, TRUE);
        gtk_stack_add_titled(GTK_STACK(stack), page, name, title);
        grid = page;
        row = 0;
        return page;
    };

    auto section = [&](const char* title) {
        gtk_grid_attach(GTK_GRID(grid), MakeSectionLabel(title), 0, row, 3, 1);
        ++row;
    };

    auto question = [&](const char* text) {
        GtkWidget* button = MakeQuestionButton(text);
        g_signal_connect(button, "clicked", G_CALLBACK(OnQuestionClicked), this);
        return button;
    };

    auto check = [&](const char* label, GtkWidget*& field, const char* help) {
        GtkWidget* button = gtk_check_button_new_with_label(label);
        field = button;
        g_signal_connect(button, "toggled", G_CALLBACK(OnPreferenceToggled), this);
        gtk_grid_attach(GTK_GRID(grid), button, 0, row, 2, 1);

        if (help != nullptr)
        {
            gtk_grid_attach(GTK_GRID(grid), question(help), 2, row, 1, 1);
        }

        ++row;
    };

    auto dropRow = [&](const char* label, GtkWidget* drop) {
        gtk_grid_attach(GTK_GRID(grid), MakeLabel(label), 0, row, 1, 1);
        gtk_widget_set_hexpand(drop, TRUE);
        gtk_grid_attach(GTK_GRID(grid), drop, 1, row, 2, 1);
        ++row;
    };

    auto scaleRow = [&](const char* label, GtkWidget* scale) {
        gtk_grid_attach(GTK_GRID(grid), MakeLabel(label), 0, row, 1, 1);
        gtk_widget_set_hexpand(scale, TRUE);
        gtk_widget_set_size_request(scale, 180, -1);
        gtk_grid_attach(GTK_GRID(grid), scale, 1, row, 2, 1);
        ++row;
    };

    makePage("display", "Display");
    section("Window");
    check("Fullscreen", _prefFullscreen, nullptr);

    _prefScale = gtk_spin_button_new_with_range(1, 8, 1);
    g_signal_connect(
        _prefScale,
        "value-changed",
        G_CALLBACK(OnPreferenceSpinChanged),
        this
    );
    gtk_grid_attach(GTK_GRID(grid), MakeLabel("Window scale"), 0, row, 1, 1);
    gtk_widget_set_hexpand(_prefScale, TRUE);
    gtk_grid_attach(GTK_GRID(grid), _prefScale, 1, row, 1, 1);
    ++row;

    check(
        "Smooth scaling",
        _prefSmooth,
        "Smooths the 384x256 display when it is scaled. Best at non-integer window sizes."
    );

    GtkStringList* themeList = gtk_string_list_new(nullptr);
    for (const char* name : ThemeNames)
    {
        gtk_string_list_append(themeList, name);
    }

    // gtk_drop_down_new() takes ownership of the model reference.
    _prefTheme = gtk_drop_down_new(G_LIST_MODEL(themeList), nullptr);
    g_signal_connect(
        _prefTheme,
        "notify::selected",
        G_CALLBACK(OnPreferenceDropChanged),
        this
    );
    dropRow("Theme", _prefTheme);

    makePage("crt", "CRT effects");
    section("CRT effects");
    check(
        "Enable CRT effects",
        _prefCrtEnabled,
        "Scanlines stay locked to the source rows; fuzz rerolls each frame. Screenshots stay clean."
    );

    _prefCrtBlackLevelIntensity = gtk_scale_new_with_range(
        GTK_ORIENTATION_HORIZONTAL,
        0,
        100,
        1
    );
    gtk_scale_set_draw_value(GTK_SCALE(_prefCrtBlackLevelIntensity), TRUE);
    gtk_widget_set_tooltip_text(
        _prefCrtBlackLevelIntensity,
        "Lift near-black pixels in the CRT-processed image so fuzz, scanlines "
        "and vignette remain visible. Set to zero for pure black. Screenshots "
        "retain the raw palette."
    );
    g_signal_connect(
        _prefCrtBlackLevelIntensity,
        "value-changed",
        G_CALLBACK(OnPreferenceScaleChanged),
        this
    );
    scaleRow("Black level", _prefCrtBlackLevelIntensity);

    auto crtLayer = [&](const char* label, GtkWidget*& enabledField, GtkWidget*& intensityField) {
        GtkWidget* enabled = gtk_check_button_new_with_label(label);
        enabledField = enabled;
        g_signal_connect(enabled, "toggled", G_CALLBACK(OnPreferenceToggled), this);
        gtk_grid_attach(GTK_GRID(grid), enabled, 0, row, 1, 1);

        GtkWidget* scale = gtk_scale_new_with_range(
            GTK_ORIENTATION_HORIZONTAL,
            0,
            100,
            1
        );
        gtk_scale_set_draw_value(GTK_SCALE(scale), TRUE);
        gtk_widget_set_hexpand(scale, TRUE);
        gtk_widget_set_size_request(scale, 150, -1);
        intensityField = scale;
        g_signal_connect(
            scale,
            "value-changed",
            G_CALLBACK(OnPreferenceScaleChanged),
            this
        );
        gtk_grid_attach(GTK_GRID(grid), scale, 1, row, 2, 1);
        ++row;
    };

    crtLayer("Scanlines", _prefCrtScanlines, _prefCrtScanlineIntensity);
    crtLayer("Fuzz", _prefCrtFuzz, _prefCrtFuzzIntensity);
    crtLayer("Vignette", _prefCrtVignette, _prefCrtVignetteIntensity);
    crtLayer("Phosphor glow", _prefCrtGlow, _prefCrtGlowIntensity);

    makePage("sound", "Sound");
    section("SoundWare");
    check(
        "Enable sound",
        _prefSoundEnabled,
        "Sound comes from the optional SoundWare add-on, not the stock machine."
    );

    _prefSoundVolume = gtk_scale_new_with_range(
        GTK_ORIENTATION_HORIZONTAL,
        0,
        100,
        1
    );
    gtk_scale_set_draw_value(GTK_SCALE(_prefSoundVolume), TRUE);
    g_signal_connect(
        _prefSoundVolume,
        "value-changed",
        G_CALLBACK(OnPreferenceScaleChanged),
        this
    );
    scaleRow("Volume", _prefSoundVolume);

    makePage("machine", "Machine");
    section("System");
    _prefCharset = MakeDropDown({"Standard", "Lowercase"}, 0);
    g_signal_connect(
        _prefCharset,
        "notify::selected",
        G_CALLBACK(OnPreferenceDropChanged),
        this
    );
    dropRow("Character set", _prefCharset);

    _prefRom = MakeDropDown({"v6.78", "v8.79"}, 0);
    g_signal_connect(
        _prefRom,
        "notify::selected",
        G_CALLBACK(OnPreferenceDropChanged),
        this
    );
    dropRow("System ROM", _prefRom);
    check(
        "Run at real speed",
        _prefSpeed,
        "Turn off to run the CPU as fast as possible."
    );

    makePage("keyboard", "Keyboard");
    section("Custom key overrides");
    gtk_grid_attach(
        GTK_GRID(grid),
        MakeWrappedLabel(
            "Unmapped host key chords use the built-in layout. Add an override "
            "to send a captured host key to a chosen Compucolor key. Alt remains "
            "reserved for emulator shortcuts.",
            true
        ),
        0,
        row,
        3,
        1
    );
    ++row;

    GtkWidget* captureControls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    _keyboardCaptureButton = gtk_button_new_with_label("Capture host key...");
    g_signal_connect(
        _keyboardCaptureButton,
        "clicked",
        G_CALLBACK(OnKeyboardCaptureClicked),
        this
    );
    GtkEventController* captureController = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(
        captureController,
        GTK_PHASE_CAPTURE
    );
    g_signal_connect(
        captureController,
        "key-pressed",
        G_CALLBACK(OnKeyboardCaptureKey),
        this
    );
    gtk_widget_add_controller(_keyboardCaptureButton, captureController);
    gtk_box_append(GTK_BOX(captureControls), _keyboardCaptureButton);

    _keyboardCaptureCancelButton = gtk_button_new_with_label("Cancel capture");
    gtk_widget_set_sensitive(_keyboardCaptureCancelButton, FALSE);
    g_signal_connect(
        _keyboardCaptureCancelButton,
        "clicked",
        G_CALLBACK(OnKeyboardCaptureCancelClicked),
        this
    );
    gtk_box_append(GTK_BOX(captureControls), _keyboardCaptureCancelButton);
    gtk_grid_attach(GTK_GRID(grid), captureControls, 0, row, 3, 1);
    ++row;

    GtkStringList* targetLabels = gtk_string_list_new(nullptr);
    _keyboardTargetKeys.clear();
    for (const auto& keyRow : OnScreenKeyRows(OnScreenKeyboardModel::Deluxe))
    {
        for (const auto& key : keyRow.keys)
        {
            const std::string label = std::string(keyRow.title) + ": " + key.label;
            gtk_string_list_append(targetLabels, label.c_str());
            _keyboardTargetKeys.push_back(key.key);
        }
    }
    // gtk_drop_down_new() takes ownership of the model reference.
    _keyboardTargetDrop = gtk_drop_down_new(G_LIST_MODEL(targetLabels), nullptr);
    gtk_drop_down_set_enable_search(GTK_DROP_DOWN(_keyboardTargetDrop), TRUE);
    g_signal_connect(
        _keyboardTargetDrop,
        "notify::selected",
        G_CALLBACK(OnKeyboardTargetChanged),
        this
    );
    gtk_grid_attach(
        GTK_GRID(grid),
        MakeLabel("Compucolor key"),
        0,
        row,
        1,
        1
    );
    gtk_widget_set_hexpand(_keyboardTargetDrop, TRUE);
    gtk_grid_attach(GTK_GRID(grid), _keyboardTargetDrop, 1, row, 2, 1);
    ++row;

    _keyboardTargetShift = gtk_check_button_new_with_label(
        "Hold Compucolor Shift with this key"
    );
    OnKeyboardTargetChanged(G_OBJECT(_keyboardTargetDrop), nullptr, this);
    gtk_grid_attach(GTK_GRID(grid), _keyboardTargetShift, 0, row, 3, 1);
    ++row;

    GtkWidget* mappingActions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    _keyboardAddOverrideButton = gtk_button_new_with_label("Add mapping");
    gtk_widget_set_sensitive(_keyboardAddOverrideButton, FALSE);
    g_signal_connect(
        _keyboardAddOverrideButton,
        "clicked",
        G_CALLBACK(OnKeyboardOverrideAddClicked),
        this
    );
    gtk_box_append(GTK_BOX(mappingActions), _keyboardAddOverrideButton);

    _keyboardResetOverridesButton = gtk_button_new_with_label("Reset to defaults");
    g_signal_connect(
        _keyboardResetOverridesButton,
        "clicked",
        G_CALLBACK(OnKeyboardOverrideResetClicked),
        this
    );
    gtk_box_append(GTK_BOX(mappingActions), _keyboardResetOverridesButton);
    gtk_grid_attach(GTK_GRID(grid), mappingActions, 0, row, 3, 1);
    ++row;

    _keyboardOverrideHint = MakeWrappedLabel(
        "Click Capture host key, press a key chord, then choose its Compucolor key.",
        true
    );
    gtk_grid_attach(GTK_GRID(grid), _keyboardOverrideHint, 0, row, 3, 1);
    ++row;

    section("Overrides in use");
    _keyboardOverrideList = gtk_list_box_new();
    gtk_list_box_set_selection_mode(
        GTK_LIST_BOX(_keyboardOverrideList),
        GTK_SELECTION_NONE
    );
    GtkWidget* overrideScroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(
        GTK_SCROLLED_WINDOW(overrideScroll),
        _keyboardOverrideList
    );
    gtk_scrolled_window_set_min_content_height(
        GTK_SCROLLED_WINDOW(overrideScroll),
        72
    );
    gtk_scrolled_window_set_max_content_height(
        GTK_SCROLLED_WINDOW(overrideScroll),
        140
    );
    gtk_scrolled_window_set_propagate_natural_height(
        GTK_SCROLLED_WINDOW(overrideScroll),
        TRUE
    );
    gtk_widget_set_vexpand(overrideScroll, TRUE);
    gtk_grid_attach(GTK_GRID(grid), overrideScroll, 0, row, 3, 1);

    GtkWidget* actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(actions, GTK_ALIGN_END);
    GtkWidget* close = gtk_button_new_with_label("Close");
    gtk_widget_add_css_class(close, "suggested-action");
    gtk_box_append(GTK_BOX(actions), close);
    gtk_box_append(GTK_BOX(content), actions);

    _preferencesWindow = CreateWindow("Preferences", 540, 480, content);
    g_signal_connect_swapped(
        close,
        "clicked",
        G_CALLBACK(gtk_window_close),
        _preferencesWindow
    );

    RefreshKeyboardOverrideList();
    SyncPreferences();
}

void Gui::BuildHelpWindow()
{
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(body, 16);
    gtk_widget_set_margin_end(body, 16);
    gtk_widget_set_margin_top(body, 16);
    gtk_widget_set_margin_bottom(body, 16);

    gtk_box_append(
        GTK_BOX(body),
        MakeWrappedLabel(
            "Host shortcuts control the emulator; other keys are sent to the Compucolor.",
            true
        )
    );
    gtk_box_append(GTK_BOX(body), MakeSectionLabel("Host shortcuts"));

    GtkWidget* shortcuts = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(shortcuts), 7);
    gtk_grid_set_column_spacing(GTK_GRID(shortcuts), 18);

    int row = 0;
    for (const auto& definition : Compucolor::Impl::App::Gtk::HotkeyDefinitions)
    {
        GtkWidget* shortcut = MakeLabel(definition.shortcut);
        gtk_widget_add_css_class(shortcut, "monospace");
        gtk_widget_set_halign(shortcut, GTK_ALIGN_END);
        gtk_grid_attach(GTK_GRID(shortcuts), shortcut, 0, row, 1, 1);
        gtk_grid_attach(
            GTK_GRID(shortcuts),
            MakeWrappedLabel(definition.description),
            1,
            row,
            1,
            1
        );
        ++row;
    }
    gtk_widget_set_hexpand(shortcuts, TRUE);
    gtk_box_append(GTK_BOX(body), shortcuts);

    gtk_box_append(GTK_BOX(body), MakeSectionLabel("PC keys on the Compucolor"));
    const std::array<std::pair<const char*, const char*>, 9> keyRows{{
        {"Letters", "Unshifted PC letters produce uppercase; Shift+letter produces lowercase."},
        {"Symbols", "Symbols follow the produced character; for example Shift+; is ':' and Shift+7 is '&'."},
        {"Windows keys", "Left Windows is AUTO; right Windows is REPEAT."},
        {"Ctrl / Shift", "Map to the Compucolor CONTROL and SHIFT keys."},
        {"Arrows / Home / Tab", "Map to the corresponding cursor and editing keys."},
        {"Insert / Delete", "Insert or delete a character."},
        {"Page Up / Page Down", "Erase page or erase line."},
        {"Pause / End", "Map to BREAK and HOME."},
        {"Enter / Backspace / F-keys", "RETURN; left-arrow/delete; function keys F1 through F15."}
    }};

    GtkWidget* mappings = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(mappings), 7);
    gtk_grid_set_column_spacing(GTK_GRID(mappings), 18);
    row = 0;
    for (const auto& [keys, description] : keyRows)
    {
        GtkWidget* keyLabel = MakeLabel(keys);
        gtk_widget_add_css_class(keyLabel, "dim-label");
        gtk_grid_attach(GTK_GRID(mappings), keyLabel, 0, row, 1, 1);
        gtk_grid_attach(
            GTK_GRID(mappings),
            MakeWrappedLabel(description),
            1,
            row,
            1,
            1
        );
        ++row;
    }
    gtk_box_append(GTK_BOX(body), mappings);

    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), body);
    gtk_widget_set_vexpand(scroll, TRUE);
    _helpWindow = CreateWindow("Keyboard & shortcuts", 700, 620, scroll);
}

void Gui::BuildAboutWindow()
{
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(body, 18);
    gtk_widget_set_margin_end(body, 18);
    gtk_widget_set_margin_top(body, 18);
    gtk_widget_set_margin_bottom(body, 18);

    GtkWidget* title = MakeLabel("Compucolor II Emulator");
    gtk_widget_add_css_class(title, "title-1");
    gtk_box_append(GTK_BOX(body), title);
    gtk_box_append(
        GTK_BOX(body),
        MakeWrappedLabel("An 8080-based home computer, emulated in C++.", true)
    );

    gtk_box_append(GTK_BOX(body), MakeSectionLabel("Features"));
    const std::array<const char*, 5> features{
        "Intel 8080 CPU with cycle-paced timing",
        "CRT controller with scrolling, blinking and plot characters",
        "Two floppy drives using .ccvf disk images",
        "Optional SoundWare add-on audio",
        "Optional mouse-controlled joystick add-on"
    };
    for (const char* feature : features)
    {
        gtk_box_append(GTK_BOX(body), MakeWrappedLabel(feature));
    }

    gtk_box_append(GTK_BOX(body), MakeSectionLabel("Credits and references"));
    gtk_box_append(
        GTK_BOX(body),
        gtk_link_button_new_with_label(
            "https://github.com/jtbattle/ccemu",
            "ccemu reference project"
        )
    );
    gtk_box_append(
        GTK_BOX(body),
        gtk_link_button_new_with_label(
            "https://www.compucolor.org",
            "Compucolor documentation and community"
        )
    );
    gtk_box_append(
        GTK_BOX(body),
        gtk_link_button_new_with_label(
            "https://github.com/superzazu/8080",
            "Intel 8080 emulation core"
        )
    );
    gtk_box_append(
        GTK_BOX(body),
        gtk_link_button_new_with_label("https://www.gtk.org", "GTK 4")
    );

    gtk_box_append(GTK_BOX(body), MakeSectionLabel("License"));
    gtk_box_append(
        GTK_BOX(body),
        MakeWrappedLabel(
            "This project is MIT licensed. See LICENSE.md for details. "
            "Third-party components retain their own licenses."
        )
    );
    gtk_box_append(
        GTK_BOX(body),
        MakeWrappedLabel("Press Alt+M to show or hide the menu.", true)
    );
    gtk_box_append(
        GTK_BOX(body),
        MakeWrappedLabel("A special thanks to Jim Battle for documentation and work in preserving this platform", true)
    );

    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), body);
    gtk_widget_set_vexpand(scroll, TRUE);
    _aboutWindow = CreateWindow("About", 560, 560, scroll);
}

void Gui::SyncPreferences()
{
    if (_preferencesWindow == nullptr)
    {
        return;
    }

    _updatingControls = true;

    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefFullscreen),
        _settings->GetBool("fullscreen")
    );
    gtk_spin_button_set_value(
        GTK_SPIN_BUTTON(_prefScale),
        std::clamp(_settings->GetInt("window_scale"), 1, 8)
    );
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefSmooth),
        _settings->GetBool("smooth_scaling")
    );

    SetSelectedIndex(_prefTheme, static_cast<int>(ThemeFromInt(_settings->GetInt("theme"))));

    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefCrtEnabled),
        _settings->GetBool("crt_effects")
    );
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefCrtScanlines),
        _settings->GetBool("crt_scanlines")
    );
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefCrtFuzz),
        _settings->GetBool("crt_fuzz")
    );
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefCrtVignette),
        _settings->GetBool("crt_vignette")
    );
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefCrtGlow),
        _settings->GetBool("crt_glow")
    );

    gtk_range_set_value(
        GTK_RANGE(_prefCrtScanlineIntensity),
        std::clamp(_settings->GetInt("crt_scanline_intensity"), 0, 100)
    );
    gtk_range_set_value(
        GTK_RANGE(_prefCrtFuzzIntensity),
        std::clamp(_settings->GetInt("crt_fuzz_intensity"), 0, 100)
    );
    gtk_range_set_value(
        GTK_RANGE(_prefCrtVignetteIntensity),
        std::clamp(_settings->GetInt("crt_vignette_intensity"), 0, 100)
    );
    gtk_range_set_value(
        GTK_RANGE(_prefCrtGlowIntensity),
        std::clamp(_settings->GetInt("crt_glow_intensity"), 0, 100)
    );
    gtk_range_set_value(
        GTK_RANGE(_prefCrtBlackLevelIntensity),
        std::clamp(_settings->GetInt("crt_black_level"), 0, 100)
    );

    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefSoundEnabled),
        _settings->GetBool("sound_enabled")
    );
    gtk_range_set_value(
        GTK_RANGE(_prefSoundVolume),
        std::clamp(_settings->GetInt("sound_volume"), 0, 100)
    );

    SetSelectedIndex(
        _prefCharset,
        _settings->GetString("charset") == "lowercase" ? 1 : 0
    );
    SetSelectedIndex(
        _prefRom,
        _settings->GetString("rom_version") == "v6.78" ? 0 : 1
    );
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(_prefSpeed),
        _emulator.IsSpeedRegulated()
    );

    _updatingControls = false;
}

void Gui::RefreshKeyboardOverrideList()
{
    if (_keyboardOverrideList == nullptr)
    {
        return;
    }

    GtkWidget* child = gtk_widget_get_first_child(_keyboardOverrideList);
    while (child != nullptr)
    {
        GtkWidget* next = gtk_widget_get_next_sibling(child);
        gtk_list_box_remove(GTK_LIST_BOX(_keyboardOverrideList), child);
        child = next;
    }

    const auto overrides = KeyboardTranslator::ParseOverrides(
        _settings->GetString("keyboard_overrides")
    );

    for (std::size_t index = 0; index < overrides.size(); ++index)
    {
        const HostKeyOverride& binding = overrides[index];
        std::string description = KeyboardTranslator::FormatHostKey(binding);
        description += "  →  ";
        description += KeyboardKeyLabel(binding.target);
        if (binding.targetShift && binding.target != CompucolorIIKey::Shift)
        {
            description += " (with Shift)";
        }

        GtkWidget* row = gtk_list_box_row_new();
        GtkWidget* controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget* label = MakeLabel(description.c_str());
        gtk_widget_set_hexpand(label, TRUE);
        gtk_box_append(GTK_BOX(controls), label);

        GtkWidget* remove = gtk_button_new_with_label("Remove");
        g_object_set_data(
            G_OBJECT(remove),
            "cc2-keyboard-override-index",
            GUINT_TO_POINTER(static_cast<guint>(index + 1))
        );
        g_signal_connect(
            remove,
            "clicked",
            G_CALLBACK(OnKeyboardOverrideRemoveClicked),
            this
        );
        gtk_box_append(GTK_BOX(controls), remove);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), controls);
        gtk_list_box_append(GTK_LIST_BOX(_keyboardOverrideList), row);
    }

    if (_keyboardResetOverridesButton != nullptr)
    {
        gtk_widget_set_sensitive(_keyboardResetOverridesButton, !overrides.empty());
    }

    if (_keyboardOverrideHint != nullptr &&
        !_keyboardCaptureActive &&
        !_capturedHostKey.has_value())
    {
        gtk_label_set_text(
            GTK_LABEL(_keyboardOverrideHint),
            overrides.empty()
                ? "No custom overrides. The built-in keyboard mapping is active."
                : "Custom overrides are active immediately; other keys keep their defaults."
        );
    }
}

void Gui::SaveKeyboardOverrides(
    const std::vector<HostKeyOverride>& overrides
)
{
    _settings->SetString(
        "keyboard_overrides",
        KeyboardTranslator::SerializeOverrides(overrides)
    );

    if (_keyboardOverridesChanged)
    {
        _keyboardOverridesChanged();
    }

    RefreshKeyboardOverrideList();
}

void Gui::OnKeyboardCaptureClicked(GtkButton* button, gpointer userData)
{
    (void)button;
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr)
    {
        return;
    }

    self->_capturedHostKey.reset();
    self->_keyboardCaptureActive = true;
    gtk_button_set_label(
        GTK_BUTTON(self->_keyboardCaptureButton),
        "Press the host key or chord..."
    );
    gtk_widget_set_sensitive(self->_keyboardCaptureCancelButton, TRUE);
    gtk_widget_set_sensitive(self->_keyboardAddOverrideButton, FALSE);
    gtk_label_set_text(
        GTK_LABEL(self->_keyboardOverrideHint),
        "Hold Shift, Ctrl or Super if needed, then press the key. Alt is reserved."
    );
    gtk_widget_grab_focus(self->_keyboardCaptureButton);
}

void Gui::OnKeyboardCaptureCancelClicked(GtkButton* button, gpointer userData)
{
    (void)button;
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr)
    {
        return;
    }

    self->_keyboardCaptureActive = false;
    self->_capturedHostKey.reset();
    gtk_button_set_label(GTK_BUTTON(self->_keyboardCaptureButton), "Capture host key...");
    gtk_widget_set_sensitive(self->_keyboardCaptureCancelButton, FALSE);
    gtk_widget_set_sensitive(self->_keyboardAddOverrideButton, FALSE);
    self->RefreshKeyboardOverrideList();
}

gboolean Gui::OnKeyboardCaptureKey(
    GtkEventControllerKey* controller,
    const guint keyval,
    const guint keycode,
    const GdkModifierType state,
    gpointer userData
)
{
    (void)controller;
    (void)keycode;
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr || !self->_keyboardCaptureActive)
    {
        return FALSE;
    }

    if (keyval == GDK_KEY_Shift_L || keyval == GDK_KEY_Shift_R ||
        keyval == GDK_KEY_Control_L || keyval == GDK_KEY_Control_R)
    {
        return TRUE;
    }

    if (keyval == GDK_KEY_Alt_L || keyval == GDK_KEY_Alt_R ||
        (state & GDK_ALT_MASK) != 0)
    {
        self->_keyboardCaptureActive = false;
        gtk_button_set_label(GTK_BUTTON(self->_keyboardCaptureButton), "Capture host key...");
        gtk_widget_set_sensitive(self->_keyboardCaptureCancelButton, FALSE);
        gtk_widget_set_sensitive(self->_keyboardAddOverrideButton, FALSE);
        self->RefreshKeyboardOverrideList();
        gtk_label_set_text(
            GTK_LABEL(self->_keyboardOverrideHint),
            "Alt is reserved for emulator shortcuts and cannot be remapped."
        );
        return TRUE;
    }

    HostKeyOverride binding;
    binding.keyval = keyval;
    binding.modifiers = KeyboardTranslator::RelevantModifiers(state);
    binding.target = CompucolorIIKey::A;
    binding.targetShift = false;
    self->_capturedHostKey = binding;
    self->_keyboardCaptureActive = false;

    const std::string label =
        "Captured: " + KeyboardTranslator::FormatHostKey(binding);
    gtk_button_set_label(GTK_BUTTON(self->_keyboardCaptureButton), label.c_str());
    gtk_widget_set_sensitive(self->_keyboardCaptureCancelButton, FALSE);
    gtk_widget_set_sensitive(self->_keyboardAddOverrideButton, TRUE);
    gtk_label_set_text(
        GTK_LABEL(self->_keyboardOverrideHint),
        "Choose a Compucolor key and add the mapping. This replaces any override for that host chord."
    );
    return TRUE;
}

void Gui::OnKeyboardOverrideAddClicked(GtkButton* button, gpointer userData)
{
    (void)button;
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr || !self->_capturedHostKey.has_value())
    {
        return;
    }

    const int selected = SelectedIndex(self->_keyboardTargetDrop);
    if (selected < 0 || static_cast<std::size_t>(selected) >= self->_keyboardTargetKeys.size())
    {
        return;
    }

    HostKeyOverride binding = self->_capturedHostKey.value();
    binding.target = self->_keyboardTargetKeys[static_cast<std::size_t>(selected)];
    binding.targetShift =
        binding.target != CompucolorIIKey::Shift &&
        gtk_check_button_get_active(GTK_CHECK_BUTTON(self->_keyboardTargetShift));

    auto overrides = KeyboardTranslator::ParseOverrides(
        self->_settings->GetString("keyboard_overrides")
    );
    std::erase_if(overrides, [&binding](const HostKeyOverride& candidate) {
        return candidate.keyval == binding.keyval &&
            candidate.modifiers == binding.modifiers;
    });
    overrides.push_back(binding);

    self->_capturedHostKey.reset();
    gtk_button_set_label(GTK_BUTTON(self->_keyboardCaptureButton), "Capture host key...");
    gtk_widget_set_sensitive(self->_keyboardAddOverrideButton, FALSE);
    self->SaveKeyboardOverrides(overrides);
    gtk_label_set_text(GTK_LABEL(self->_keyboardOverrideHint), "Mapping added.");
}

void Gui::OnKeyboardOverrideResetClicked(GtkButton* button, gpointer userData)
{
    (void)button;
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr)
    {
        return;
    }

    self->_capturedHostKey.reset();
    self->_keyboardCaptureActive = false;
    gtk_button_set_label(GTK_BUTTON(self->_keyboardCaptureButton), "Capture host key...");
    gtk_widget_set_sensitive(self->_keyboardCaptureCancelButton, FALSE);
    gtk_widget_set_sensitive(self->_keyboardAddOverrideButton, FALSE);
    self->SaveKeyboardOverrides({});
}

void Gui::OnKeyboardOverrideRemoveClicked(GtkButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr)
    {
        return;
    }

    const guint storedIndex = GPOINTER_TO_UINT(
        g_object_get_data(G_OBJECT(button), "cc2-keyboard-override-index")
    );
    if (storedIndex == 0)
    {
        return;
    }

    auto overrides = KeyboardTranslator::ParseOverrides(
        self->_settings->GetString("keyboard_overrides")
    );
    const std::size_t index = storedIndex - 1;
    if (index >= overrides.size())
    {
        return;
    }

    overrides.erase(overrides.begin() + static_cast<std::ptrdiff_t>(index));
    self->SaveKeyboardOverrides(overrides);
}

void Gui::OnKeyboardTargetChanged(
    GObject* object,
    GParamSpec* spec,
    gpointer userData
)
{
    (void)object;
    (void)spec;
    auto* self = static_cast<Gui*>(userData);
    if (self == nullptr || self->_keyboardTargetShift == nullptr)
    {
        return;
    }

    const int selected = SelectedIndex(self->_keyboardTargetDrop);
    const bool targetIsShift = selected >= 0 &&
        static_cast<std::size_t>(selected) < self->_keyboardTargetKeys.size() &&
        self->_keyboardTargetKeys[static_cast<std::size_t>(selected)] ==
            CompucolorIIKey::Shift;
    gtk_widget_set_sensitive(self->_keyboardTargetShift, !targetIsShift);

    if (targetIsShift)
    {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(self->_keyboardTargetShift), FALSE);
    }
}

void Gui::OnPreferenceToggled(GtkCheckButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || self->_updatingControls)
    {
        return;
    }

    const bool active = gtk_check_button_get_active(button);

    if (button == GTK_CHECK_BUTTON(self->_prefFullscreen))
    {
        self->SetFullscreen(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefSmooth))
    {
        self->SetSmooth(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefCrtEnabled))
    {
        self->SetCrtEffects(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefCrtScanlines))
    {
        self->SetCrtScanlines(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefCrtFuzz))
    {
        self->SetCrtFuzz(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefCrtVignette))
    {
        self->SetCrtVignette(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefCrtGlow))
    {
        self->SetCrtGlow(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefSoundEnabled))
    {
        self->SetSoundEnabled(active);
    }
    else if (button == GTK_CHECK_BUTTON(self->_prefSpeed))
    {
        self->SetRealSpeed(active);
    }
}

void Gui::OnPreferenceScaleChanged(GtkRange* range, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || self->_updatingControls)
    {
        return;
    }

    const int value = static_cast<int>(std::lround(gtk_range_get_value(range)));

    if (range == GTK_RANGE(self->_prefCrtScanlineIntensity))
    {
        self->SetCrtScanlineIntensity(value);
    }
    else if (range == GTK_RANGE(self->_prefCrtFuzzIntensity))
    {
        self->SetCrtFuzzIntensity(value);
    }
    else if (range == GTK_RANGE(self->_prefCrtVignetteIntensity))
    {
        self->SetCrtVignetteIntensity(value);
    }
    else if (range == GTK_RANGE(self->_prefCrtGlowIntensity))
    {
        self->SetCrtGlowIntensity(value);
    }
    else if (range == GTK_RANGE(self->_prefCrtBlackLevelIntensity))
    {
        self->SetCrtBlackLevelIntensity(value);
    }
    else if (range == GTK_RANGE(self->_prefSoundVolume))
    {
        self->SetSoundVolume(value);
    }
}

void Gui::OnPreferenceSpinChanged(GtkSpinButton* spin, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || self->_updatingControls)
    {
        return;
    }

    if (spin == GTK_SPIN_BUTTON(self->_prefScale))
    {
        self->SetScale(static_cast<int>(gtk_spin_button_get_value(spin)));
    }
}

void Gui::OnPreferenceDropChanged(
    GObject* object,
    [[maybe_unused]] GParamSpec* spec,
    gpointer userData
)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || self->_updatingControls)
    {
        return;
    }

    if (object == G_OBJECT(self->_prefTheme))
    {
        const int theme = SelectedIndex(self->_prefTheme);
        self->_settings->SetInt("theme", theme);
        self->_display->SetTheme(ThemeFromInt(theme));
    }
    else if (object == G_OBJECT(self->_prefCharset))
    {
        const bool lowercase = SelectedIndex(self->_prefCharset) == 1;
        self->_settings->SetString("charset", lowercase ? "lowercase" : "standard");
        self->_emulator.SetLowercaseCharset(lowercase);
    }
    else if (object == G_OBJECT(self->_prefRom))
    {
        const bool oldRom = SelectedIndex(self->_prefRom) == 0;
        self->_settings->SetString("rom_version", oldRom ? "v6.78" : "v8.79");
        self->_emulator.SetRomVersion(
            oldRom ? Compucolor::RomVersion::V6_78 : Compucolor::RomVersion::V8_79
        );
    }
}

void Gui::OnQuestionClicked(GtkButton* button, gpointer userData)
{
    (void)userData;

    const char* text = gtk_widget_get_tooltip_text(GTK_WIDGET(button));
    GtkAlertDialog* dialog = gtk_alert_dialog_new("%s", text != nullptr ? text : "");
    gtk_alert_dialog_set_modal(dialog, TRUE);
    gtk_alert_dialog_show(dialog, GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(button))));
    g_object_unref(dialog);
}

void Gui::BuildDebugWindows()
{
    // CPU ------------------------------------------------------------------
    {
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_margin_start(content, 10);
        gtk_widget_set_margin_end(content, 10);
        gtk_widget_set_margin_top(content, 10);
        gtk_widget_set_margin_bottom(content, 10);

        auto addLabel = [content](GtkWidget*& field) {
            field = gtk_label_new("");
            gtk_label_set_xalign(GTK_LABEL(field), 0.0f);
            gtk_label_set_selectable(GTK_LABEL(field), TRUE);
            gtk_widget_add_css_class(field, "monospace");
            gtk_box_append(GTK_BOX(content), field);
        };

        gtk_box_append(GTK_BOX(content), MakeSectionLabel("State"));
        addLabel(_cpuStateLabel);
        addLabel(_cpuRegistersLabel);
        addLabel(_cpuFlagsLabel);
        gtk_box_append(GTK_BOX(content), MakeSectionLabel("Next instruction"));
        addLabel(_cpuInstructionLabel);

        GtkWidget* controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        _cpuPauseButton = gtk_button_new_with_label("Pause");
        g_object_set_data(G_OBJECT(_cpuPauseButton), "cc2-cpu", const_cast<char*>("pause"));
        g_signal_connect(
            _cpuPauseButton,
            "clicked",
            G_CALLBACK(OnCpuControlClicked),
            this
        );
        gtk_box_append(GTK_BOX(controls), _cpuPauseButton);

        auto addCpuButton = [this, controls](const char* label, const char* action) {
            GtkWidget* button = gtk_button_new_with_label(label);
            g_object_set_data(G_OBJECT(button), "cc2-cpu", const_cast<char*>(action));
            g_signal_connect(button, "clicked", G_CALLBACK(OnCpuControlClicked), this);
            gtk_box_append(GTK_BOX(controls), button);
        };

        addCpuButton("Reset", "reset");
        addCpuButton("Hard Reset", "hard-reset");
        gtk_box_append(GTK_BOX(content), MakeSectionLabel("Control"));
        gtk_box_append(GTK_BOX(content), controls);
        gtk_box_append(
            GTK_BOX(content),
            MakeLabel("Pause the machine before editing memory.", true)
        );

        _cpuWindow = CreateWindow("CPU - Debug", 520, 340, content);
    }

    // Memory ---------------------------------------------------------------
    {
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_margin_start(content, 10);
        gtk_widget_set_margin_end(content, 10);
        gtk_widget_set_margin_top(content, 10);
        gtk_widget_set_margin_bottom(content, 10);

        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_box_append(GTK_BOX(row), MakeLabel("Address"));
        _memoryAddressEntry = gtk_entry_new();
        gtk_editable_set_text(GTK_EDITABLE(_memoryAddressEntry), "4000");
        gtk_editable_set_max_width_chars(GTK_EDITABLE(_memoryAddressEntry), 5);
        gtk_widget_set_size_request(_memoryAddressEntry, 70, -1);
        g_signal_connect(
            _memoryAddressEntry,
            "activate",
            G_CALLBACK(OnMemoryGotoClicked),
            this
        );
        gtk_box_append(GTK_BOX(row), _memoryAddressEntry);

        GtkWidget* gotoButton = gtk_button_new_with_label("Goto");
        g_signal_connect(gotoButton, "clicked", G_CALLBACK(OnMemoryGotoClicked), this);
        gtk_box_append(GTK_BOX(row), gotoButton);

        GtkWidget* back = gtk_button_new_with_label("-64");
        g_object_set_data(G_OBJECT(back), "cc2-memory", const_cast<char*>("-64"));
        g_signal_connect(back, "clicked", G_CALLBACK(OnMemoryGotoClicked), this);
        gtk_box_append(GTK_BOX(row), back);

        GtkWidget* forward = gtk_button_new_with_label("+64");
        g_object_set_data(G_OBJECT(forward), "cc2-memory", const_cast<char*>("+64"));
        g_signal_connect(forward, "clicked", G_CALLBACK(OnMemoryGotoClicked), this);
        gtk_box_append(GTK_BOX(row), forward);
        gtk_box_append(GTK_BOX(content), row);

        _memoryRegionLabel = MakeLabel("Region: ROM", true);
        gtk_box_append(GTK_BOX(content), _memoryRegionLabel);

        GtkWidget* scroll = MakeScrollableText();
        _memoryText = GetTextViewChild(scroll);
        gtk_box_append(GTK_BOX(content), scroll);

        GtkWidget* editRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_box_append(GTK_BOX(editRow), MakeLabel("Edit"));
        _memoryEditAddress = gtk_entry_new();
        gtk_editable_set_max_width_chars(GTK_EDITABLE(_memoryEditAddress), 5);
        gtk_entry_set_placeholder_text(GTK_ENTRY(_memoryEditAddress), "Addr");
        gtk_widget_set_size_request(_memoryEditAddress, 70, -1);
        gtk_box_append(GTK_BOX(editRow), _memoryEditAddress);
        _memoryEditValue = gtk_entry_new();
        gtk_editable_set_max_width_chars(GTK_EDITABLE(_memoryEditValue), 3);
        gtk_entry_set_placeholder_text(GTK_ENTRY(_memoryEditValue), "Value");
        gtk_widget_set_size_request(_memoryEditValue, 70, -1);
        gtk_box_append(GTK_BOX(editRow), _memoryEditValue);
        _memoryApplyButton = gtk_button_new_with_label("Apply");
        g_signal_connect(
            _memoryApplyButton,
            "clicked",
            G_CALLBACK(OnMemoryApplyClicked),
            this
        );
        gtk_box_append(GTK_BOX(editRow), _memoryApplyButton);
        gtk_box_append(GTK_BOX(content), editRow);

        _memoryWindow = CreateWindow("Memory - Debug", 620, 480, content);
    }

    // Ports ----------------------------------------------------------------
    {
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_margin_start(content, 10);
        gtk_widget_set_margin_end(content, 10);
        gtk_widget_set_margin_top(content, 10);
        gtk_widget_set_margin_bottom(content, 10);

        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        _portRecord = gtk_check_button_new_with_label("Record trace");
        g_signal_connect(
            _portRecord,
            "toggled",
            G_CALLBACK(OnDebugRecordToggled),
            this
        );
        gtk_box_append(GTK_BOX(row), _portRecord);
        GtkWidget* clear = gtk_button_new_with_label("Clear");
        g_object_set_data(G_OBJECT(clear), "cc2-debug", const_cast<char*>("clear"));
        g_signal_connect(clear, "clicked", G_CALLBACK(OnDebugButtonClicked), this);
        gtk_box_append(GTK_BOX(row), clear);
        gtk_box_append(GTK_BOX(content), row);

        GtkWidget* filters = gtk_expander_new("Filters");
        GtkWidget* filterBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_set_margin_start(filterBox, 8);
        gtk_widget_set_margin_top(filterBox, 6);

        GtkWidget* filterRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        _portFilterEnabled = gtk_check_button_new_with_label("Enabled");
        _portFilterStop = gtk_check_button_new_with_label("Stop on match");
        gtk_box_append(GTK_BOX(filterRow), _portFilterEnabled);
        gtk_box_append(GTK_BOX(filterRow), _portFilterStop);
        gtk_box_append(GTK_BOX(filterBox), filterRow);

        GtkWidget* rangeRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        _portFilterRange = gtk_check_button_new_with_label("Port range");
        gtk_box_append(GTK_BOX(rangeRow), _portFilterRange);
        gtk_box_append(GTK_BOX(rangeRow), MakeLabel("From"));
        _portFrom = gtk_entry_new();
        gtk_editable_set_text(GTK_EDITABLE(_portFrom), "00");
        gtk_editable_set_max_width_chars(GTK_EDITABLE(_portFrom), 3);
        gtk_widget_set_size_request(_portFrom, 60, -1);
        gtk_box_append(GTK_BOX(rangeRow), _portFrom);
        gtk_box_append(GTK_BOX(rangeRow), MakeLabel("To"));
        _portTo = gtk_entry_new();
        gtk_editable_set_text(GTK_EDITABLE(_portTo), "FF");
        gtk_editable_set_max_width_chars(GTK_EDITABLE(_portTo), 3);
        gtk_widget_set_size_request(_portTo, 60, -1);
        gtk_box_append(GTK_BOX(rangeRow), _portTo);
        gtk_box_append(GTK_BOX(filterBox), rangeRow);

        GtkWidget* directionRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        _portDirection = MakeDropDown({"Any", "Read", "Write"}, 0);
        gtk_box_append(GTK_BOX(directionRow), MakeLabel("Direction"));
        gtk_box_append(GTK_BOX(directionRow), _portDirection);
        GtkWidget* rearm = gtk_button_new_with_label("Rearm");
        g_object_set_data(G_OBJECT(rearm), "cc2-debug", const_cast<char*>("rearm"));
        g_signal_connect(rearm, "clicked", G_CALLBACK(OnDebugButtonClicked), this);
        gtk_box_append(GTK_BOX(directionRow), rearm);
        _portTriggered = MakeLabel("Triggered: no", true);
        gtk_box_append(GTK_BOX(directionRow), _portTriggered);
        gtk_box_append(GTK_BOX(filterBox), directionRow);

        gtk_expander_set_child(GTK_EXPANDER(filters), filterBox);
        gtk_box_append(GTK_BOX(content), filters);

        _portJoystickLabel = nullptr;
        gtk_box_append(
            GTK_BOX(content),
            MakeLabel("Newest first - 512 entries buffered", true)
        );

        GtkWidget* scroll = MakeScrollableText();
        _portText = GetTextViewChild(scroll);
        gtk_widget_set_size_request(_portText, 620, 260);
        gtk_box_append(GTK_BOX(content), scroll);

        _portsWindow = CreateWindow("Ports - Debug", 780, 540, content);
    }

    // Trace ----------------------------------------------------------------
    {
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_margin_start(content, 10);
        gtk_widget_set_margin_end(content, 10);
        gtk_widget_set_margin_top(content, 10);
        gtk_widget_set_margin_bottom(content, 10);

        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        _traceRecord = gtk_check_button_new_with_label("Record trace");
        g_signal_connect(
            _traceRecord,
            "toggled",
            G_CALLBACK(OnDebugRecordToggled),
            this
        );
        gtk_box_append(GTK_BOX(row), _traceRecord);
        GtkWidget* clear = gtk_button_new_with_label("Clear");
        g_object_set_data(G_OBJECT(clear), "cc2-debug", const_cast<char*>("clear"));
        g_signal_connect(clear, "clicked", G_CALLBACK(OnDebugButtonClicked), this);
        gtk_box_append(GTK_BOX(row), clear);
        gtk_box_append(GTK_BOX(content), row);

        GtkWidget* filters = gtk_expander_new("Filters");
        GtkWidget* filterBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_set_margin_start(filterBox, 8);
        gtk_widget_set_margin_top(filterBox, 6);

        GtkWidget* filterRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        _traceFilterEnabled = gtk_check_button_new_with_label("Enabled");
        _traceFilterStop = gtk_check_button_new_with_label("Stop on match");
        gtk_box_append(GTK_BOX(filterRow), _traceFilterEnabled);
        gtk_box_append(GTK_BOX(filterRow), _traceFilterStop);
        gtk_box_append(GTK_BOX(filterBox), filterRow);

        GtkWidget* rangeRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        _traceFilterRange = gtk_check_button_new_with_label("PC range");
        gtk_box_append(GTK_BOX(rangeRow), _traceFilterRange);
        gtk_box_append(GTK_BOX(rangeRow), MakeLabel("From"));
        _tracePcFrom = gtk_entry_new();
        gtk_editable_set_text(GTK_EDITABLE(_tracePcFrom), "0000");
        gtk_editable_set_max_width_chars(GTK_EDITABLE(_tracePcFrom), 5);
        gtk_widget_set_size_request(_tracePcFrom, 70, -1);
        gtk_box_append(GTK_BOX(rangeRow), _tracePcFrom);
        gtk_box_append(GTK_BOX(rangeRow), MakeLabel("To"));
        _tracePcTo = gtk_entry_new();
        gtk_editable_set_text(GTK_EDITABLE(_tracePcTo), "FFFF");
        gtk_editable_set_max_width_chars(GTK_EDITABLE(_tracePcTo), 5);
        gtk_widget_set_size_request(_tracePcTo, 70, -1);
        gtk_box_append(GTK_BOX(rangeRow), _tracePcTo);
        gtk_box_append(GTK_BOX(filterBox), rangeRow);

        GtkWidget* textRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_box_append(GTK_BOX(textRow), MakeLabel("Mnemonic contains"));
        _traceTextFilter = gtk_entry_new();
        gtk_widget_set_hexpand(_traceTextFilter, TRUE);
        gtk_box_append(GTK_BOX(textRow), _traceTextFilter);
        gtk_box_append(GTK_BOX(filterBox), textRow);

        GtkWidget* triggerRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget* rearm = gtk_button_new_with_label("Rearm");
        g_object_set_data(G_OBJECT(rearm), "cc2-debug", const_cast<char*>("rearm"));
        g_signal_connect(rearm, "clicked", G_CALLBACK(OnDebugButtonClicked), this);
        gtk_box_append(GTK_BOX(triggerRow), rearm);
        _traceTriggered = MakeLabel("Triggered: no", true);
        gtk_box_append(GTK_BOX(triggerRow), _traceTriggered);
        gtk_box_append(GTK_BOX(filterBox), triggerRow);

        gtk_expander_set_child(GTK_EXPANDER(filters), filterBox);
        gtk_box_append(GTK_BOX(content), filters);

        gtk_box_append(
            GTK_BOX(content),
            MakeLabel("Newest first - shows the last 512 instructions", true)
        );

        GtkWidget* scroll = MakeScrollableText();
        _traceText = GetTextViewChild(scroll);
        gtk_widget_set_size_request(_traceText, 680, 280);
        gtk_box_append(GTK_BOX(content), scroll);

        _traceWindow = CreateWindow("Trace - Debug", 880, 580, content);
    }

    // TMS5501 --------------------------------------------------------------
    {
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_margin_start(content, 10);
        gtk_widget_set_margin_end(content, 10);
        gtk_widget_set_margin_top(content, 10);
        gtk_widget_set_margin_bottom(content, 10);
        _tmsLabel = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(_tmsLabel), 0.0f);
        gtk_label_set_selectable(GTK_LABEL(_tmsLabel), TRUE);
        gtk_widget_add_css_class(_tmsLabel, "monospace");
        gtk_box_append(GTK_BOX(content), _tmsLabel);
        _tmsWindow = CreateWindow("TMS5501 - Debug", 520, 360, content);
    }

    // SMC5027 --------------------------------------------------------------
    {
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_margin_start(content, 10);
        gtk_widget_set_margin_end(content, 10);
        gtk_widget_set_margin_top(content, 10);
        gtk_widget_set_margin_bottom(content, 10);
        _smcLabel = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(_smcLabel), 0.0f);
        gtk_label_set_selectable(GTK_LABEL(_smcLabel), TRUE);
        gtk_widget_add_css_class(_smcLabel, "monospace");
        gtk_box_append(GTK_BOX(content), _smcLabel);
        _smcWindow = CreateWindow("SMC5027 - Debug", 520, 360, content);
    }

    // Replay status --------------------------------------------------------
    {
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_margin_start(content, 10);
        gtk_widget_set_margin_end(content, 10);
        gtk_widget_set_margin_top(content, 10);
        gtk_widget_set_margin_bottom(content, 10);
        _replayLabel = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(_replayLabel), 0.0f);
        gtk_label_set_selectable(GTK_LABEL(_replayLabel), TRUE);
        gtk_widget_add_css_class(_replayLabel, "monospace");
        gtk_box_append(GTK_BOX(content), _replayLabel);
        _replayWindow = CreateWindow("Replay Status", 420, 300, content);
    }
}

void Gui::UpdateDebugWindows()
{
    if (_debug)
    {
        // UI-only ring buffers are expensive at instruction frequency. Only
        // fill them while the windows that read them are visible.
        _debug->SetCaptureEnabled(_showTraceDebug || _showPortDebug);
    }

    UpdateCpuDebug();
    UpdateMemoryDebug();
    UpdatePortDebug();
    UpdateTraceDebug();
    UpdateTms5501Debug();
    UpdateSmc5027Debug();
    UpdateReplayDebug();
}

void Gui::UpdateCpuDebug()
{
    if (!_showCpuDebug || !_debug)
    {
        return;
    }

    const auto cpu = _debug->GetCpuState();

    std::ostringstream state;
    state << "PC " << FormatHex(cpu.pc, 4)
          << "    SP " << FormatHex(cpu.sp, 4)
          << "    CYC " << cpu.cycles << "\n"
          << "Emulated time " << (cpu.emulatedNanoseconds / 1000) << " us\n"
          << "Interrupt " << (cpu.interruptPending ? "pending" : "none")
          << "    RST " << FormatHex(cpu.interruptVector, 2)
          << "    IFF " << (cpu.iff ? "set" : "clear");

    std::ostringstream registers;
    registers << "A " << FormatHex(cpu.a, 2)
              << "   B " << FormatHex(cpu.b, 2)
              << "   C " << FormatHex(cpu.c, 2)
              << "   D " << FormatHex(cpu.d, 2) << "\n"
              << "E " << FormatHex(cpu.e, 2)
              << "   H " << FormatHex(cpu.h, 2)
              << "   L " << FormatHex(cpu.l, 2)
              << "   HL " << FormatHex(
                     static_cast<std::uint32_t>(cpu.h) << 8 | cpu.l,
                     4
                 );

    std::ostringstream flags;
    flags << "S " << (cpu.sf ? "1" : "0")
          << "  Z " << (cpu.zf ? "1" : "0")
          << "  H " << (cpu.hf ? "1" : "0")
          << "  P " << (cpu.pf ? "1" : "0")
          << "  C " << (cpu.cf ? "1" : "0")
          << "  I " << (cpu.iff ? "1" : "0")
          << "  HALT " << (cpu.halted ? "1" : "0");

    const std::array<std::uint8_t, 3> bytes = {
        _debug->ReadMemory(cpu.pc),
        _debug->ReadMemory(static_cast<std::uint16_t>(cpu.pc + 1)),
        _debug->ReadMemory(static_cast<std::uint16_t>(cpu.pc + 2))
    };

    const auto instruction = Compucolor::Impl::App::Disassemble8080(
        bytes.data(),
        cpu.pc
    );

    std::ostringstream text;
    text << FormatHex(cpu.pc, 4) << ": " << instruction.text << "\n"
         << "Bytes: " << FormatHex(bytes[0], 2) << ' '
         << FormatHex(bytes[1], 2) << ' ' << FormatHex(bytes[2], 2);

    gtk_label_set_text(GTK_LABEL(_cpuStateLabel), state.str().c_str());
    gtk_label_set_text(GTK_LABEL(_cpuRegistersLabel), registers.str().c_str());
    gtk_label_set_text(GTK_LABEL(_cpuFlagsLabel), flags.str().c_str());
    gtk_label_set_text(GTK_LABEL(_cpuInstructionLabel), text.str().c_str());

    const bool paused = _emulator.IsPaused();
    gtk_button_set_label(GTK_BUTTON(_cpuPauseButton), paused ? "Resume" : "Pause");
}

void Gui::UpdateMemoryDebug()
{
    if (!_showMemoryDebug || !_debug)
    {
        return;
    }

    std::ostringstream out;

    for (int rowIndex = 0; rowIndex < 8; rowIndex++)
    {
        const std::uint16_t rowAddress = static_cast<std::uint16_t>(
            _memoryViewAddress + rowIndex * 8
        );

        out << FormatHex(rowAddress, 4) << "  ";

        std::array<char, 9> ascii{};
        ascii[8] = '\0';

        for (int column = 0; column < 8; column++)
        {
            const std::uint16_t address = static_cast<std::uint16_t>(
                rowAddress + column
            );
            const std::uint8_t byte = _debug->ReadMemory(address);
            out << FormatHex(byte, 2) << ' ';
            ascii[static_cast<std::size_t>(column)] =
                byte >= 0x20 && byte <= 0x7E ? static_cast<char>(byte) : '.';
        }

        out << " " << ascii.data() << '\n';
    }

    SetText(_memoryText, out.str());

    const std::string region =
        std::string("Region: ") + MemoryRegion(_memoryViewAddress) +
        (_emulator.IsPaused() ? "" : "  -  running (edits disabled)");
    gtk_label_set_text(GTK_LABEL(_memoryRegionLabel), region.c_str());

    if (_memoryApplyButton != nullptr)
    {
        gtk_widget_set_sensitive(_memoryApplyButton, _emulator.IsPaused());
    }
}

void Gui::UpdatePortDebug()
{
    if (!_showPortDebug || !_debug)
    {
        return;
    }

    _portFilter.enabled = gtk_check_button_get_active(
        GTK_CHECK_BUTTON(_portFilterEnabled)
    );
    _portFilter.stopOnMatch = gtk_check_button_get_active(
        GTK_CHECK_BUTTON(_portFilterStop)
    );
    _portFilter.filterByPort = gtk_check_button_get_active(
        GTK_CHECK_BUTTON(_portFilterRange)
    );

    std::uint16_t from = 0;
    std::uint16_t to = 0;

    if (ParseHexAddress(ReadEntryText(_portFrom).c_str(), from))
    {
        _portFilter.portFrom = static_cast<std::uint8_t>(from & 0xFF);
    }

    if (ParseHexAddress(ReadEntryText(_portTo).c_str(), to))
    {
        _portFilter.portTo = static_cast<std::uint8_t>(to & 0xFF);
    }

    switch (SelectedIndex(_portDirection))
    {
        case 1:
            _portFilter.direction = DebugPortDirection::Read;
            break;
        case 2:
            _portFilter.direction = DebugPortDirection::Write;
            break;
        default:
            _portFilter.direction = DebugPortDirection::Any;
            break;
    }

    _debug->SetPortFilter(_portFilter);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(_portRecord), _debugRecording);

    if (_portJoystickLabel != nullptr)
    {
        std::ostringstream joystick;
        joystick << "Live joystick: disabled (future feature)";
        gtk_label_set_text(GTK_LABEL(_portJoystickLabel), joystick.str().c_str());
    }
    gtk_label_set_text(
        GTK_LABEL(_portTriggered),
        _debug->IsPortTriggered() ? "Triggered: yes" : "Triggered: no"
    );

    std::ostringstream out;

    const auto ports = _debug->GetPorts();

    for (auto it = ports.rbegin(); it != ports.rend(); ++it)
    {
        out << it->sequence << "  "
            << FormatHex(it->pc, 4) << "  "
            << (it->isWrite ? "OUT" : " IN") << "  "
            << FormatHex(it->port, 2) << "  "
            << FormatHex(it->value, 2) << "  "
            << ByteBits(it->value) << "  "
            << PortDevice(it->port) << '\n';
    }

    SetText(_portText, out.str());
}

void Gui::UpdateTraceDebug()
{
    if (!_showTraceDebug || !_debug)
    {
        return;
    }

    _instructionFilter.enabled = gtk_check_button_get_active(
        GTK_CHECK_BUTTON(_traceFilterEnabled)
    );
    _instructionFilter.stopOnMatch = gtk_check_button_get_active(
        GTK_CHECK_BUTTON(_traceFilterStop)
    );
    _instructionFilter.filterByPc = gtk_check_button_get_active(
        GTK_CHECK_BUTTON(_traceFilterRange)
    );

    std::uint16_t from = 0;
    std::uint16_t to = 0;

    if (ParseHexAddress(ReadEntryText(_tracePcFrom).c_str(), from))
    {
        _instructionFilter.pcFrom = from;
    }

    if (ParseHexAddress(ReadEntryText(_tracePcTo).c_str(), to))
    {
        _instructionFilter.pcTo = to;
    }

    _instructionFilter.text = ReadEntryText(_traceTextFilter);
    _debug->SetInstructionFilter(_instructionFilter);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(_traceRecord), _debugRecording);
    gtk_label_set_text(
        GTK_LABEL(_traceTriggered),
        _debug->IsInstructionTriggered() ? "Triggered: yes" : "Triggered: no"
    );

    std::ostringstream out;

    const auto instructions = _debug->GetInstructions();

    for (auto it = instructions.rbegin(); it != instructions.rend(); ++it)
    {
        const auto instruction = Compucolor::Impl::App::Disassemble8080(
            it->bytes.data(),
            it->before.pc
        );

        std::string flags;
        flags += it->before.sf ? 'S' : '-';
        flags += it->before.zf ? 'Z' : '-';
        flags += it->before.hf ? 'H' : '-';
        flags += it->before.pf ? 'P' : '-';
        flags += it->before.cf ? 'C' : '-';
        flags += it->before.iff ? 'I' : '-';

        out << it->sequence << "  "
            << FormatHex(it->before.pc, 4) << "  "
            << FormatHex(it->bytes[0], 2) << ' '
            << FormatHex(it->bytes[1], 2) << ' '
            << FormatHex(it->bytes[2], 2) << "  "
            << instruction.text << "  "
            << it->cycles << "  "
            << flags << '\n';
    }

    SetText(_traceText, out.str());
}

void Gui::UpdateTms5501Debug()
{
    if (!_showTms5501Debug || !_debug)
    {
        return;
    }

    const auto state = _debug->GetTms5501State();

    std::ostringstream out;
    out << "STATUS\n";
    out << "SSTATUS " << FormatHex(state.status, 2) << "  " << ByteBits(state.status)
        << "\nFE OVR RCV RBL XBE INT FBD SBD (bit 7 first)\n\n";
    out << "INTERRUPTS\n";
    out << "Mask    " << FormatHex(state.intMask, 2) << "  " << ByteBits(state.intMask) << '\n';
    out << "Pending " << FormatHex(state.intStatus, 2) << "  " << ByteBits(state.intStatus) << '\n';
    out << "RST vector: " << FormatHex(state.pendingInterrupt, 2)
        << "\nINT7..INT0: timer5, timer4, TX, RX, timer3, sensor, timer2, timer1\n\n";
    out << "TIMERS\n";
    out << "1 " << FormatHex(state.timers[0], 2)
        << "   2 " << FormatHex(state.timers[1], 2)
        << "   3 " << FormatHex(state.timers[2], 2)
        << "   4 " << FormatHex(state.timers[3], 2)
        << "   5 " << FormatHex(state.timers[4], 2) << "\n\n";
    out << "SERIAL AND I/O\n";
    out << "Rate " << FormatHex(state.rate, 2)
        << "   DSC " << FormatHex(state.dscCmd, 2)
        << "   RX " << FormatHex(state.rxData, 2)
        << "   TX " << FormatHex(state.txData, 2)
        << "   depth " << static_cast<unsigned int>(state.txDataCount) << '\n';
    out << "Serial " << (state.serialSelected ? "selected" : "idle")
        << "   Audio TXD " << (state.audioLevel ? "high" : "low") << '\n';
    out << "Outport " << FormatHex(state.outport, 2) << "  " << ByteBits(state.outport) << '\n';
    out << "FDD1 " << (state.floppy1Selected ? "selected" : "idle")
        << "   FDD2 " << (state.floppy2Selected ? "selected" : "idle");

    gtk_label_set_text(GTK_LABEL(_tmsLabel), out.str().c_str());
}

void Gui::UpdateSmc5027Debug()
{
    if (!_showSmc5027Debug || !_debug)
    {
        return;
    }

    const auto state = _debug->GetSmc5027State();

    std::ostringstream out;
    out << "REGISTERS\n";
    out << "Cursor X " << static_cast<unsigned int>(state.cursorX)
        << "   Cursor Y " << static_cast<unsigned int>(state.cursorY) << '\n';
    out << "First display row " << static_cast<unsigned int>(state.firstDisplayRow)
        << " of 32\n\n";
    out << "VIEWPORT\n";

    for (int row = 0; row < 32; row++)
    {
        if (row != 0 && row % 16 == 0)
        {
            out << '\n';
        }

        if (row == state.firstDisplayRow)
        {
            out << '[' << FormatHex(row, 2) << "] ";
        }
        else
        {
            out << ' ' << FormatHex(row, 2) << "  ";
        }
    }

    out << "\n\nHighlighted row is the current scroll origin.";

    gtk_label_set_text(GTK_LABEL(_smcLabel), out.str().c_str());
}

void Gui::UpdateReplayDebug()
{
    const bool active = _replayRecording || _replayProgress.active;

    if (!_showReplayStatus && !active)
    {
        return;
    }

    const auto formatTime = [](const std::uint64_t nanoseconds) {
        if (nanoseconds == std::numeric_limits<std::uint64_t>::max())
        {
            return std::string("none");
        }

        std::ostringstream out;
        out << (nanoseconds / 1000) << " us";
        return out.str();
    };

    std::ostringstream out;
    out << "Recording  " << (_replayRecording ? "active" : "off") << '\n';
    out << "Replay     " << (_replayProgress.active ? "active" : "idle") << "\n\n";
    out << "Now        " << formatTime(_replayProgress.currentNanoseconds) << '\n';
    out << "Next input " << formatTime(_replayProgress.nextEventNanoseconds) << '\n';
    out << "Stop       "
        << (_replayProgress.active
                ? formatTime(_replayProgress.stopNanoseconds)
                : std::string("n/a"))
        << '\n';
    out << "Input      " << _replayProgress.appliedEvents
        << " / " << _replayProgress.totalEvents << "\n\n";
    out << "Times are in emulated machine time, not wall clock time.\n";
    out << "Live keyboard input is ignored during replay.";

    gtk_label_set_text(GTK_LABEL(_replayLabel), out.str().c_str());
}

void Gui::ApplyStartupSettings()
{
    ApplyMachineSettings();
    ApplySoundSettings();

    for (int drive = 0; drive < 2; drive++)
    {
        const std::string path = _settings->GetString(DiskSettingKey(drive));

        if (!path.empty())
        {
            MountDisk(drive, path);
        }
    }
}

void Gui::ApplyMachineSettings()
{
    _emulator.SetLowercaseCharset(_settings->GetString("charset") == "lowercase");
    _emulator.SetSpeedRegulated(_settings->GetBool("speed_regulated"));
    _emulator.SetJoystickEnabled(false);

    if (_settings->GetString("rom_version") == "v6.78")
    {
        _emulator.SetRomVersion(Compucolor::RomVersion::V6_78);
    }
}

void Gui::ApplySoundSettings()
{
    if (!_audio)
    {
        return;
    }

    const int volume = std::clamp(_settings->GetInt("sound_volume"), 0, 100);
    _audio->SetVolume(static_cast<float>(volume) / 100.0f);
    _audio->SetEnabled(_settings->GetBool("sound_enabled"));
}

void Gui::SetFullscreen(const bool fullscreen)
{
    _settings->SetBool("fullscreen", fullscreen);
    _windowChanged = true;
    SyncPreferences();
}

void Gui::SetScale(const int scale)
{
    _settings->SetInt("window_scale", std::clamp(scale, 1, 8));
    _settings->SetBool("fullscreen", false);
    _windowChanged = true;
    SyncPreferences();
}

void Gui::SetSmooth(const bool smooth)
{
    _settings->SetBool("smooth_scaling", smooth);
    _display->SetSmooth(smooth);
    SyncPreferences();
}

void Gui::OpenBrowser(const BrowserMode mode, const int drive)
{
    _browserMode = mode;
    _browserDrive = drive;

    const bool stateBrowser = mode == BrowserMode::SaveState
        || mode == BrowserMode::LoadState;
    const bool saveBrowser = mode != BrowserMode::Mount
        && mode != BrowserMode::LoadState;

    std::error_code error;
    fs::path start;

    if (stateBrowser)
    {
        const fs::path statePath(_settings->GetString("state_path"));

        if (statePath.has_parent_path())
        {
            start = statePath.parent_path();

            if (!fs::is_directory(start, error))
            {
                start.clear();
            }
        }
    }

    if (start.empty())
    {
        start = _settings->GetString("last_disk_dir");
    }

    if (start.empty() || !fs::is_directory(start, error))
    {
        start = fs::is_directory("disks", error) ? fs::path("disks") : fs::current_path(error);
    }

    _browserDir = fs::absolute(start, error).string();

    if (mode == BrowserMode::SaveAs)
    {
        const auto floppy = _emulator.GetFloppy(drive);
        _browserFile = floppy
            ? fs::path(floppy->GetMountedPath()).filename().string()
            : std::string();
    }
    else if (mode == BrowserMode::SaveReplay)
    {
        _browserFile = "replay.cc2replay.json";
    }
    else if (stateBrowser)
    {
        _browserFile = fs::path(_settings->GetString("state_path")).filename().string();
    }
    else
    {
        _browserFile.clear();
    }

    GtkFileDialog* dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_modal(dialog, TRUE);

    std::string title;

    switch (mode)
    {
        case BrowserMode::Mount:
            title = std::string("Mount Disk ") + DriveLabel(drive);
            break;
        case BrowserMode::SaveAs:
            title = std::string("Save Disk ") + DriveLabel(drive) + " As";
            break;
        case BrowserMode::SaveReplay:
            title = "Save Replay Recording";
            break;
        case BrowserMode::SaveState:
            title = "Save Emulator State";
            break;
        case BrowserMode::LoadState:
            title = "Load Emulator State";
            break;
    }

    gtk_file_dialog_set_title(dialog, title.c_str());

    if (!_browserDir.empty())
    {
        GFile* folder = g_file_new_for_path(_browserDir.c_str());
        gtk_file_dialog_set_initial_folder(dialog, folder);
        g_object_unref(folder);
    }

    if (saveBrowser && !_browserFile.empty())
    {
        gtk_file_dialog_set_initial_name(dialog, _browserFile.c_str());
    }

    GtkFileFilter* filter = gtk_file_filter_new();

    if (mode == BrowserMode::SaveReplay)
    {
        gtk_file_filter_set_name(filter, "Replay bundles (*.cc2replay.json)");
        gtk_file_filter_add_pattern(filter, "*.cc2replay.json");
    }
    else if (stateBrowser)
    {
        gtk_file_filter_set_name(filter, "Emulator state (*.json)");
        gtk_file_filter_add_suffix(filter, "json");
    }
    else
    {
        gtk_file_filter_set_name(filter, "Compucolor disk images (*.ccvf)");
        gtk_file_filter_add_suffix(filter, "ccvf");
    }

    GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    g_object_unref(filter);
    g_object_unref(filters);

    auto* context = new FileChosenContext{this, static_cast<int>(mode)};

    if (saveBrowser)
    {
        gtk_file_dialog_save(
            dialog,
            GTK_WINDOW(_window),
            nullptr,
            OnFileChosen,
            context
        );
    }
    else
    {
        gtk_file_dialog_open(
            dialog,
            GTK_WINDOW(_window),
            nullptr,
            OnFileChosen,
            context
        );
    }

    g_object_unref(dialog);
}

void Gui::OnFileChosen(GObject* source, GAsyncResult* result, gpointer userData)
{
    auto* context = static_cast<FileChosenContext*>(userData);
    Gui* self = context->self;
    const BrowserMode mode = static_cast<BrowserMode>(context->mode);
    delete context;

    GError* error = nullptr;
    GFile* file = mode == BrowserMode::Mount || mode == BrowserMode::LoadState
        ? gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, &error)
        : gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), result, &error);

    if (error != nullptr)
    {
        if (!g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
        {
            self->ShowErrorDialog(error->message);
        }

        g_clear_error(&error);
        return;
    }

    if (file == nullptr)
    {
        return;
    }

    char* path = g_file_get_path(file);
    g_object_unref(file);

    if (path == nullptr)
    {
        return;
    }

    self->_browserMode = mode;
    self->AcceptBrowser(path);
    g_free(path);
}

void Gui::AcceptBrowser(const std::string& path)
{
    fs::path target(path);

    if (target.empty())
    {
        return;
    }

    _browserDir = target.parent_path().string();
    _browserFile = target.filename().string();

    if (_browserMode == BrowserMode::SaveAs && target.extension().empty())
    {
        target += DiskExtension;
    }

    if (_browserMode == BrowserMode::SaveReplay)
    {
        if (target.extension().empty())
        {
            target += ReplayFileNameSuffix;
        }

        _settings->SetString("last_disk_dir", target.parent_path().string());

        if (_startReplayRecording)
        {
            _startReplayRecording(target.string());
        }

        return;
    }

    if (_browserMode == BrowserMode::SaveState || _browserMode == BrowserMode::LoadState)
    {
        if (target.extension().empty())
        {
            target += StateExtension;
        }

        _settings->SetString("last_disk_dir", target.parent_path().string());

        if (_browserMode == BrowserMode::SaveState)
        {
            SaveState(target.string());
        }
        else
        {
            LoadState(target.string());
        }

        return;
    }

    if (_browserMode == BrowserMode::SaveAs)
    {
        const auto floppy = _emulator.GetFloppy(_browserDrive);
        std::string saveError;

        if (floppy && floppy->SaveAs(target.string(), saveError))
        {
            _settings->SetString(DiskSettingKey(_browserDrive), target.string());
            _settings->SetString("last_disk_dir", target.parent_path().string());
            ShowStatus("Saved disk " + target.filename().string());
        }
        else
        {
            ReportError(
                saveError.empty() ? "Unable to save disk image." : saveError
            );
        }

        return;
    }

    if (MountDisk(_browserDrive, target.string()))
    {
        ShowStatus(
            "Mounted " + target.filename().string() +
            " in drive " + DriveLabel(_browserDrive)
        );
    }
}

bool Gui::MountDisk(const int drive, const std::string& path)
{
    const auto floppy = _emulator.GetFloppy(drive);

    if (!floppy)
    {
        return false;
    }

    std::string error;

    if (!floppy->Mount(path, error))
    {
        ReportError(error.empty() ? "Unable to mount disk image." : error);
        return false;
    }

    _settings->SetString(DiskSettingKey(drive), path);
    _settings->SetString("last_disk_dir", fs::path(path).parent_path().string());

    return true;
}

void Gui::EjectDisk(const int drive)
{
    if (const auto floppy = _emulator.GetFloppy(drive))
    {
        floppy->Eject();
        _settings->SetString(DiskSettingKey(drive), "");
        ShowStatus(std::string("Ejected drive ") + DriveLabel(drive));
    }
}

void Gui::SaveDisk(const int drive)
{
    const auto floppy = _emulator.GetFloppy(drive);
    std::string error;

    if (floppy && !floppy->Save(error))
    {
        ReportError(error.empty() ? "Unable to save disk image." : error);
        return;
    }

    if (floppy)
    {
        ShowStatus("Saved " + fs::path(floppy->GetMountedPath()).filename().string());
    }
}

void Gui::GuardUnsaved(const std::vector<int>& drives, std::function<void()> action)
{
    std::vector<int> modified;

    for (const int drive : drives)
    {
        if (IsModified(drive))
        {
            modified.push_back(drive);
        }
    }

    if (modified.empty())
    {
        action();
        return;
    }

    std::string detail;

    for (const int drive : modified)
    {
        if (!detail.empty())
        {
            detail += '\n';
        }

        detail += std::string("Disk ") + DriveLabel(drive) + " has unsaved changes.";
    }

    detail += "\n\nSave before continuing?";

    GtkAlertDialog* dialog = gtk_alert_dialog_new("%s", "Unsaved Disk Changes");
    gtk_alert_dialog_set_detail(dialog, detail.c_str());
    gtk_alert_dialog_set_modal(dialog, TRUE);

    const char* buttons[] = {"Cancel", "Discard", "Save and continue", nullptr};
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_set_default_button(dialog, 2);

    auto* context = new UnsavedContext{
        this,
        std::move(modified),
        std::move(action)
    };

    gtk_alert_dialog_choose(
        dialog,
        GTK_WINDOW(_window),
        nullptr,
        OnUnsavedChosen,
        context
    );
    g_object_unref(dialog);
}

bool Gui::IsModified(const int drive) const
{
    const auto floppy = _emulator.GetFloppy(drive);

    return floppy && floppy->IsMounted() && floppy->IsModified();
}

void Gui::OnUnsavedChosen(GObject* source, GAsyncResult* result, gpointer userData)
{
    auto* context = static_cast<UnsavedContext*>(userData);
    Gui* self = context->self;

    GError* error = nullptr;
    const int choice = gtk_alert_dialog_choose_finish(
        GTK_ALERT_DIALOG(source),
        result,
        &error
    );

    if (error != nullptr)
    {
        g_clear_error(&error);
        delete context;
        return;
    }

    std::function<void()> run;

    if (choice == 2)
    {
        bool allSaved = true;

        for (const int drive : context->drives)
        {
            const auto floppy = self->_emulator.GetFloppy(drive);
            std::string saveError;

            if (floppy && !floppy->Save(saveError))
            {
                self->ReportError(
                    saveError.empty() ? "Unable to save disk image." : saveError
                );
                allSaved = false;
            }
        }

        if (allSaved)
        {
            run = std::move(context->action);
        }
    }
    else if (choice == 1)
    {
        run = std::move(context->action);
    }

    delete context;

    if (run)
    {
        run();
    }
}

void Gui::ShowErrorDialog(const std::string& message)
{
    GtkAlertDialog* dialog = gtk_alert_dialog_new("%s", "Error");
    gtk_alert_dialog_set_detail(dialog, message.c_str());
    gtk_alert_dialog_set_modal(dialog, TRUE);

    const char* buttons[] = {"OK", nullptr};
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_set_default_button(dialog, 0);

    gtk_alert_dialog_choose(
        dialog,
        GTK_WINDOW(_window),
        nullptr,
        OnErrorChosen,
        this
    );
    g_object_unref(dialog);
}

void Gui::OnErrorChosen(GObject* source, GAsyncResult* result, gpointer userData)
{
    (void)userData;

    GError* error = nullptr;
    gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, &error);

    if (error != nullptr)
    {
        g_clear_error(&error);
    }
}

void Gui::OnDiskControlClicked(GtkButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || button == nullptr)
    {
        return;
    }

    const int drive = GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(button), "cc2-drive")
    );
    const auto* action = static_cast<const char*>(
        g_object_get_data(G_OBJECT(button), "cc2-action")
    );

    if (action == nullptr)
    {
        return;
    }

    if (std::strcmp(action, "mount") == 0)
    {
        self->GuardUnsaved({drive}, [self, drive] {
            self->OpenBrowser(BrowserMode::Mount, drive);
        });
    }
    else if (std::strcmp(action, "eject") == 0)
    {
        self->GuardUnsaved({drive}, [self, drive] {
            self->EjectDisk(drive);
        });
    }
    else if (std::strcmp(action, "save") == 0)
    {
        self->SaveDisk(drive);
    }
    else if (std::strcmp(action, "save-as") == 0)
    {
        self->GuardUnsaved({drive}, [self, drive] {
            self->OpenBrowser(BrowserMode::SaveAs, drive);
        });
    }
}

void Gui::OnCpuControlClicked(GtkButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || button == nullptr)
    {
        return;
    }

    const auto* action = static_cast<const char*>(
        g_object_get_data(G_OBJECT(button), "cc2-cpu")
    );

    if (action == nullptr)
    {
        return;
    }

    if (std::strcmp(action, "pause") == 0)
    {
        self->TogglePause();
    }
    else if (std::strcmp(action, "reset") == 0)
    {
        self->_emulator.Reset(false);
    }
    else if (std::strcmp(action, "hard-reset") == 0)
    {
        self->_emulator.Reset(true);
    }

    self->UpdateActions();
}

void Gui::OnMemoryGotoClicked(GtkButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr)
    {
        return;
    }

    const auto* action = button != nullptr
        ? static_cast<const char*>(g_object_get_data(G_OBJECT(button), "cc2-memory"))
        : nullptr;

    if (action != nullptr)
    {
        if (std::strcmp(action, "-64") == 0)
        {
            self->_memoryViewAddress = static_cast<std::uint16_t>(
                self->_memoryViewAddress - 64
            );
        }
        else if (std::strcmp(action, "+64") == 0)
        {
            self->_memoryViewAddress = static_cast<std::uint16_t>(
                self->_memoryViewAddress + 64
            );
        }

        SetEntryText(
            self->_memoryAddressEntry,
            FormatHex(self->_memoryViewAddress, 4)
        );
        return;
    }

    std::uint16_t parsed = 0;

    if (!ParseHexAddress(
            ReadEntryText(self->_memoryAddressEntry).c_str(),
            parsed
        ))
    {
        self->ShowStatus("Enter a hexadecimal address (0000-FFFF)");
        return;
    }

    self->_memoryViewAddress = static_cast<std::uint16_t>(parsed & 0xFFC0);
    SetEntryText(
        self->_memoryAddressEntry,
        FormatHex(self->_memoryViewAddress, 4)
    );
}

void Gui::OnMemoryApplyClicked(GtkButton* button, gpointer userData)
{
    (void)button;

    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || !self->_debug)
    {
        return;
    }

    if (!self->_emulator.IsPaused())
    {
        self->ShowStatus("Pause the machine before editing memory.");
        return;
    }

    std::uint16_t address = 0;
    std::uint16_t value = 0;

    if (!ParseHexAddress(
            ReadEntryText(self->_memoryEditAddress).c_str(),
            address
        ))
    {
        self->ShowStatus("Enter a hexadecimal address (0000-FFFF)");
        return;
    }

    if (!ParseHexAddress(
            ReadEntryText(self->_memoryEditValue).c_str(),
            value
        ) || value > 0xFF)
    {
        self->ShowStatus("Enter a hexadecimal byte (00-FF)");
        return;
    }

    self->_debug->WriteMemory(address, static_cast<std::uint8_t>(value));
    self->ShowStatus(
        "Wrote " + FormatHex(value, 2) + " to " + FormatHex(address, 4)
    );
}

void Gui::OnDebugRecordToggled(GtkCheckButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || button == nullptr)
    {
        return;
    }

    self->_debugRecording = gtk_check_button_get_active(button);

    if (self->_debugHub)
    {
        self->_debugHub->SetEnabled(self->_debugRecording);
    }

    if (self->_debug)
    {
        self->_debug->SetEnabled(self->_debugRecording);
    }

    self->UpdateActions();
}

void Gui::OnDebugButtonClicked(GtkButton* button, gpointer userData)
{
    auto* self = static_cast<Gui*>(userData);

    if (self == nullptr || button == nullptr || !self->_debug)
    {
        return;
    }

    const auto* action = static_cast<const char*>(
        g_object_get_data(G_OBJECT(button), "cc2-debug")
    );

    if (action == nullptr)
    {
        return;
    }

    if (std::strcmp(action, "clear") == 0)
    {
        self->_debug->Clear();
    }
    else if (std::strcmp(action, "rearm") == 0)
    {
        self->_debug->RearmTriggers();
    }
}

std::string Gui::ReadEntryText(GtkWidget* entry)
{
    if (entry == nullptr || !GTK_IS_EDITABLE(entry))
    {
        return {};
    }

    const char* text = gtk_editable_get_text(GTK_EDITABLE(entry));

    return text != nullptr ? std::string(text) : std::string();
}

void Gui::SetEntryText(GtkWidget* entry, const std::string& text)
{
    if (entry != nullptr && GTK_IS_EDITABLE(entry))
    {
        gtk_editable_set_text(GTK_EDITABLE(entry), text.c_str());
    }
}

std::string Gui::ByteBits(const std::uint8_t value)
{
    std::string bits(8, '0');

    for (std::size_t i = 0; i < bits.size(); i++)
    {
        bits[7 - i] = (value & (1U << i)) ? '1' : '0';
    }

    return bits;
}

bool Gui::ParseHexAddress(const char* text, std::uint16_t& address)
{
    if (text == nullptr || *text == '\0')
    {
        return false;
    }

    std::uint32_t value = 0;

    for (const char* cursor = text; *cursor != '\0'; ++cursor)
    {
        std::uint32_t digit = 0;

        if (*cursor >= '0' && *cursor <= '9')
        {
            digit = static_cast<std::uint32_t>(*cursor - '0');
        }
        else if (*cursor >= 'a' && *cursor <= 'f')
        {
            digit = static_cast<std::uint32_t>(*cursor - 'a') + 10;
        }
        else if (*cursor >= 'A' && *cursor <= 'F')
        {
            digit = static_cast<std::uint32_t>(*cursor - 'A') + 10;
        }
        else
        {
            return false;
        }

        value = value * 16 + digit;

        if (value > UINT16_MAX)
        {
            return false;
        }
    }

    address = static_cast<std::uint16_t>(value);

    return true;
}

const char* Gui::MemoryRegion(const std::uint16_t address)
{
    if (address < 0x4000)
    {
        return "ROM";
    }

    if (address < 0x6000)
    {
        return "RAM";
    }

    if (address < 0x7000)
    {
        return "Video RAM alias";
    }

    if (address < 0x8000)
    {
        return "Video RAM";
    }

    return "RAM";
}

const char* Gui::PortDevice(const std::uint8_t port)
{
    if (port <= 0x1F)
    {
        return "TMS5501";
    }

    if (port == 0x20 || port == 0xA0)
    {
        return "Joystick X";
    }

    if (port == 0x21 || port == 0xA1)
    {
        return "Joystick Y";
    }

    if (port == 0x30 || port == 0xB0)
    {
        return "Joystick status";
    }

    if (port >= 0x60 && port <= 0x7F)
    {
        return "SMC5027";
    }

    if (port >= 0x80 && port <= 0x9F)
    {
        return "CRT timing PROM";
    }

    return "unmapped";
}

const char* Gui::DriveLabel(const int drive)
{
    return drive == 0 ? "A" : "B";
}

const char* Gui::DiskSettingKey(const int drive)
{
    return drive == 0 ? "disk_a_path" : "disk_b_path";
}
