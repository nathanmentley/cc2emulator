
#include "Program.h"

#include "Hotkeys.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <utility>

using std::make_shared;
using std::make_unique;
using std::optional;
using std::shared_ptr;

using Compucolor::Common::PluginManager;

using Compucolor::Logger::ConsoleLoggerProvider;
using Compucolor::Logger::LogLevel;

using Compucolor::Keyboard::CompucolorIIKey;

using Compucolor::Impl::App::AsciiKeyMap;
using Compucolor::Impl::App::KeyChord;
using Compucolor::Impl::App::LetterboxViewport;
using Compucolor::Impl::App::Settings;
using Compucolor::Impl::App::Gtk::HotkeyAction;
using Compucolor::Impl::App::Gtk::IsAltKey;
using Compucolor::Impl::App::Gtk::MatchHotkey;
using Compucolor::Impl::App::Gtk::HostKeyOverride;
using Compucolor::Impl::App::Gtk::KeyboardTranslator;
using Compucolor::Impl::App::Gtk::Program;
using Compucolor::Impl::App::Gtk::ThemeFromInt;

namespace
{
    constexpr auto OneShotKeyTimeout = std::chrono::milliseconds(200);
    // Keep keys held long enough for the CC2 keyboard scan to observe them,
    // but short enough to not bottleneck fast typing.
    constexpr auto MinKeyHoldTime = std::chrono::milliseconds(30);
    constexpr auto MinKeyGapTime = std::chrono::milliseconds(20);

    bool IsOneShotPhysicalKey(const guint keyval)
    {
        // Left Super/Windows is mapped to the CC2 AUTO command.
        return keyval == GDK_KEY_Super_L;
    }

    GtkApplication* CreateApplication()
    {
        GtkApplication* application = gtk_application_new(
            "com.poketrirx.ColorCueEmu",
            G_APPLICATION_DEFAULT_FLAGS
        );

        // GtkApplicationWindow must be created after the application's startup
        // signal. Register now, before the window is built, so the startup
        // signal has already fired by the time gtk_application_window_new()
        // adds the window.
        GError* error = nullptr;

        if (!g_application_register(G_APPLICATION(application), nullptr, &error))
        {
            const std::string message =
                error != nullptr ? error->message : "unknown error";

            if (error != nullptr)
            {
                g_error_free(error);
            }

            g_object_unref(application);

            throw std::runtime_error(
                "Unable to register the GTK application: " + message
            );
        }

        return application;
    }

    GtkApplicationWindow* CreateWindow(
        GtkApplication* application,
        const Settings& settings
    )
    {
        GtkApplicationWindow* window = GTK_APPLICATION_WINDOW(
            gtk_application_window_new(application)
        );

        const int scale = std::clamp(settings.GetInt("window_scale"), 1, 8);

        gtk_window_set_title(GTK_WINDOW(window), "Compucolor II Emulator");
        gtk_window_set_default_size(
            GTK_WINDOW(window),
            384 * scale,
            256 * scale
        );
        gtk_application_add_window(application, GTK_WINDOW(window));

        return window;
    }
}

Program::Program(ProgramArguments arguments):
    _settingsPath(Settings::DefaultPath()),
    _arguments(std::move(arguments)),
    _settings(LoadSettings(_settingsPath)),
    _application(CreateApplication()),
    _window(CreateWindow(_application, *_settings)),
    _loggerProvider(make_shared<ConsoleLoggerProvider>(LogLevel::Debug)),
    _configuration(make_shared<Compucolor::Impl::App::Configuration>()),
    _display(make_shared<Compucolor::Impl::App::Gtk::Display>()),
    _audio(make_shared<Compucolor::Impl::App::Gtk::AudioOutput>()),
    _manager(
        make_shared<PluginManager>(
            _loggerProvider,
            _display,
            _audio,
            RequireSetting("logger_impl"),
            RequireSetting("intel8080_impl"),
            RequireSetting("memory_impl"),
            RequireSetting("scheduler_impl"),
            RequireSetting("keyboard_impl"),
            RequireSetting("joystick_impl"),
            RequireSetting("floppyA_impl"),
            RequireSetting("floppyB_impl"),
            RequireSetting("smc5027_impl"),
            RequireSetting("crt_impl"),
            RequireSetting("tms5501_impl"),
            RequireSetting("compucolor_impl")
        )
    ),
    _debugMonitor(make_shared<Compucolor::Impl::App::DebugMonitor>(_manager->GetMemory())),
    _jsonlSink(
        _arguments.traceJsonlPath.empty()
            ? nullptr
            : make_shared<Compucolor::Impl::App::JsonlDebugSink>(
                _arguments.traceJsonlPath,
                _arguments.traceFilters
            )
    ),
    _debugHub(make_shared<Compucolor::Impl::App::DebugHub>()),
    _inputRecorder(make_shared<Compucolor::Impl::App::Replay::InputRecorder>()),
    _replaySink(make_shared<Compucolor::Impl::App::Replay::ReplayInputSink>()),
    _emulator(make_unique<Compucolor::CompucolorEmulatorProcessor>(
        _manager->GetCompucolor(),
        _debugHub
    )),
    _gui(make_unique<Compucolor::Impl::App::Gtk::Gui>(
        _window,
        _settings,
        *_emulator,
        _debugMonitor,
        _debugHub,
        _display,
        _audio
    )),
    _keyboardTranslator(make_unique<Compucolor::Impl::App::Gtk::KeyboardTranslator>())
{
    _debugHub->AddSink(_debugMonitor);
    _debugHub->AddSink(_replaySink);

    if (_jsonlSink)
    {
        _debugHub->AddSink(_jsonlSink);
    }

    // A CLI trace request starts recording immediately; otherwise recording
    // stays off until the Debug menu enables it.
    _debugHub->SetEnabled(_jsonlSink != nullptr);
    _debugMonitor->SetEnabled(_jsonlSink != nullptr);

    _display->SetSmooth(_settings->GetBool("smooth_scaling"));
    _display->SetTheme(ThemeFromInt(_settings->GetInt("theme")));
    _display->SetCrtEffects(_settings->GetBool("crt_effects"));
    _display->SetCrtIntensities(
        _settings->GetInt("crt_scanline_intensity"),
        _settings->GetInt("crt_fuzz_intensity"),
        _settings->GetInt("crt_vignette_intensity"),
        _settings->GetInt("crt_glow_intensity")
    );
    _display->SetCrtBlackLevel(_settings->GetInt("crt_black_level"));
    _display->SetCrtLayers(
        _settings->GetBool("crt_scanlines"),
        _settings->GetBool("crt_fuzz"),
        _settings->GetBool("crt_vignette"),
        _settings->GetBool("crt_glow")
    );

    _gui->SetQuitHandler([this] {
        _exiting = true;
        if (_application != nullptr)
        {
            g_application_quit(G_APPLICATION(_application));
        }
    });
    _gui->SetReplayHandlers(
        [this](const std::string& path) { StartReplayRecording(path); },
        [this] { StopReplayRecording(); }
    );
    _gui->SetKeyboardOverridesChanged([this] {
        _keyboardOverrides = KeyboardTranslator::ParseOverrides(
            _settings->GetString("keyboard_overrides")
        );
    });
    _keyboardOverrides = KeyboardTranslator::ParseOverrides(
        _settings->GetString("keyboard_overrides")
    );
    _gui->SetVirtualKeyHandler(
        [this](std::uint32_t source, EmulatedKey key, bool down) {
            InjectVirtualKey(source, key, down);
        }
    );

    g_signal_connect(
        _application,
        "activate",
        G_CALLBACK(OnActivate),
        this
    );
    g_signal_connect(
        _window,
        "close-request",
        G_CALLBACK(OnCloseRequest),
        this
    );

    (void)_gui->Init();
    _gui->ApplyStartupSettings();

    InstallInputControllers();
    ApplyWindowChange();
}

Program::~Program()
{
    // Child windows are destroy-with-parent. Tear them down before the main
    // window so an early Run() failure cannot leave Gui holding dangling
    // window pointers.
    if (_gui)
    {
        _gui->Shutdown();
    }

    if (_window != nullptr)
    {
        gtk_window_destroy(GTK_WINDOW(_window));
        _window = nullptr;
    }

    if (_application != nullptr)
    {
        g_object_unref(_application);
        _application = nullptr;
    }
}

void Program::InstallInputControllers()
{
    GtkWidget* display = _display->GetWidget();

    if (display == nullptr)
    {
        return;
    }

    gtk_widget_set_focusable(display, TRUE);
    gtk_widget_set_focus_on_click(display, TRUE);

    // Attach to the main window so keyboard input still reaches the emulator
    // after interacting with menus or panel buttons. BUBBLE phase lets text
    // entries and menu navigation handle keys before we see them.
    GtkEventController* key = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(key, GTK_PHASE_BUBBLE);
    g_signal_connect(key, "key-pressed", G_CALLBACK(OnKeyPressed), this);
    g_signal_connect(key, "key-released", G_CALLBACK(OnKeyReleased), this);
    gtk_widget_add_controller(GTK_WIDGET(_window), key);

    GtkEventController* motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "motion", G_CALLBACK(OnMotion), this);
    gtk_widget_add_controller(display, motion);

    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
    g_signal_connect(click, "pressed", G_CALLBACK(OnClickPressed), this);
    g_signal_connect(click, "released", G_CALLBACK(OnClickReleased), this);
    gtk_widget_add_controller(display, GTK_EVENT_CONTROLLER(click));

    // Release held keys when the window loses focus (e.g. Alt-Tab), not when
    // focus moves between widgets inside the window.
    GtkEventController* focus = gtk_event_controller_focus_new();
    g_signal_connect(focus, "leave", G_CALLBACK(OnFocusLeave), this);
    g_signal_connect(
        focus,
        "enter",
        G_CALLBACK(+[](GtkEventControllerFocus*, gpointer userData) {
            auto* self = static_cast<Program*>(userData);

            if (self != nullptr && self->_gui != nullptr)
            {
                self->_gui->FocusDisplay();
            }
        }),
        this
    );
    gtk_widget_add_controller(GTK_WIDGET(_window), focus);
}

void Program::ApplyWindowChange()
{
    const int scale = std::clamp(_settings->GetInt("window_scale"), 1, 8);

    if (GtkWidget* display = _display->GetWidget())
    {
        gtk_widget_set_size_request(display, 384 * scale, 256 * scale);
    }

    const bool fullscreen = _settings->GetBool("fullscreen");

    if (fullscreen)
    {
        gtk_window_fullscreen(GTK_WINDOW(_window));
    }
    else
    {
        gtk_window_unfullscreen(GTK_WINDOW(_window));
        gtk_window_set_default_size(
            GTK_WINDOW(_window),
            384 * scale,
            256 * scale
        );
    }

    _gui->FocusDisplay();
}

std::string Program::RequireSetting(const std::string& key) const
{
    if (const optional<std::string> value = _configuration->GetSetting(key))
    {
        return value.value();
    }

    throw std::runtime_error(
        "Missing setting '" + key +
        "' in app.config. Run the emulator from the directory that contains app.config."
    );
}

std::shared_ptr<Settings> Program::LoadSettings(const std::string& path)
{
    auto settings = make_shared<Settings>();
    settings->Load(path);

    return settings;
}

bool Program::HandleHotkey(
    const guint keyval,
    const GdkModifierType state
)
{
    const bool hostModifier = (state & GDK_ALT_MASK) != 0 || IsAltKey(keyval);

    if (!hostModifier)
    {
        return false;
    }

    // Alt is host-only. While a text field owns the keyboard, swallow it
    // without dispatching a shortcut so typing cannot change configuration.
    if (_gui->WantsKeyboard())
    {
        return true;
    }

    const bool shift = (state & GDK_SHIFT_MASK) != 0;
    const bool control = (state & GDK_CONTROL_MASK) != 0;
    const bool system = (state & GDK_SUPER_MASK) != 0;

    if (const auto action = MatchHotkey(keyval, shift);
        action && !control && !system)
    {
        DispatchHotkey(*action);
    }

    // Consume the Alt key itself and any unbound Alt chord: neither may reach
    // the emulated Compucolor keyboard.
    return true;
}

void Program::DispatchHotkey(const HotkeyAction action)
{
    switch (action)
    {
        case HotkeyAction::Fullscreen:
            _gui->SetFullscreen(!_settings->GetBool("fullscreen"));
            break;

        case HotkeyAction::Scale1:
        case HotkeyAction::Scale2:
        case HotkeyAction::Scale3:
        case HotkeyAction::Scale4:
        {
            const int scale =
                static_cast<int>(action) - static_cast<int>(HotkeyAction::Scale1) + 1;
            _gui->SetScale(scale);
            break;
        }

        case HotkeyAction::SmoothScaling:
            _gui->SetSmooth(!_settings->GetBool("smooth_scaling"));
            break;

        case HotkeyAction::CrtEffects:
            _gui->ToggleCrtEffects();
            break;

        case HotkeyAction::Sound:
            _gui->ToggleSound();
            break;

        case HotkeyAction::ToggleMenu:
            _gui->ToggleMenu();
            break;

        case HotkeyAction::Screenshot:
            _gui->SaveScreenshot();
            break;

        case HotkeyAction::SaveState:
            _gui->OpenSaveStateBrowser();
            break;

        case HotkeyAction::LoadState:
            _gui->OpenLoadStateBrowser();
            break;

        case HotkeyAction::ToggleReplayRecording:
            _gui->ToggleReplayRecording();
            break;

        case HotkeyAction::Pause:
            _gui->TogglePause();
            break;

        case HotkeyAction::RealSpeed:
            _gui->ToggleRealSpeed();
            break;

        case HotkeyAction::DiskPanel:
            _gui->ToggleDiskPanel();
            break;

        case HotkeyAction::OnScreenKeyboard:
            _gui->ToggleOnScreenKeyboard();
            break;

        case HotkeyAction::Joystick:
            _gui->ToggleJoystick();
            break;

        case HotkeyAction::TraceRecording:
            _gui->ToggleTraceRecording();
            break;

        case HotkeyAction::ClearTraces:
            _gui->ClearTraces();
            break;

        case HotkeyAction::CpuDebug:
            _gui->ToggleCpuDebug();
            break;

        case HotkeyAction::Preferences:
            _gui->ShowPreferences();
            break;

        case HotkeyAction::KeyboardHelp:
            _gui->ShowKeyboardHelp();
            break;

        case HotkeyAction::About:
            _gui->ShowAbout();
            break;

        case HotkeyAction::Quit:
            _gui->RequestQuit();
            break;
    }

    if (_gui->ConsumeWindowChange())
    {
        ApplyWindowChange();
    }
}

bool Program::ProcessKeyPress(
    const guint keyval,
    const guint keycode,
    const GdkModifierType state
)
{
    if (HandleHotkey(keyval, state))
    {
        return true;
    }

    // Don't forward new keyboard input while a text field wants it.
    // Existing keys are still released below, regardless of focus.
    if (_gui->WantsKeyboard())
    {
        return true;
    }

    // Replay is the only source of emulated key events while it is active.
    // Host hotkeys and GUI navigation above this point still work.
    if (_replaySink->IsActive())
    {
        return true;
    }

    const GdkModifierType modifiers =
        KeyboardTranslator::RelevantModifiers(state);
    const auto override = std::find_if(
        _keyboardOverrides.begin(),
        _keyboardOverrides.end(),
        [keyval, modifiers](const HostKeyOverride& binding) {
            return binding.keyval == keyval && binding.modifiers == modifiers;
        }
    );

    if (override != _keyboardOverrides.end())
    {
        PressChord(
            keycode,
            KeyChord{override->target, override->targetShift}
        );
        return true;
    }

    // Shift is part of the chord resolved from the typed character below.
    // Forwarding it as well would double-apply it: PC Shift+Semicolon
    // resolves to ':', but CC2 Shift+Colon is '*'.
    if (keyval == GDK_KEY_Shift_L || keyval == GDK_KEY_Shift_R)
    {
        return true;
    }

    // Ctrl is handled as a host/modifier key; forwarding it separately makes it
    // easy to get stuck (swallowed release) and turns fast typing into Ctrl+char
    // graphics (e.g. D -> diamond).
    if (keyval == GDK_KEY_Control_L || keyval == GDK_KEY_Control_R)
    {
        return true;
    }

    const bool shift = (state & GDK_SHIFT_MASK) != 0;

    // Digits and punctuation go through their character so PC symbols land on
    // the matching CC2 keys.
    if (const optional<char> character =
        Compucolor::Impl::App::Gtk::KeyboardTranslator::ToAscii(keyval, shift))
    {
        if (const optional<KeyChord> chord = AsciiKeyMap::Lookup(character.value()))
        {
            PressChord(keycode, chord.value());
        }

        return true;
    }

    if (const optional<CompucolorIIKey> key =
        Compucolor::Impl::App::Gtk::KeyboardTranslator::ConvertKey(keyval))
    {
        const bool wasAlreadyPressed = _pressedKeys.contains(keycode);

        PressPhysicalKeys(keycode, { key.value() });

        // Super_L is mapped to AUTO. Some desktop environments swallow its
        // release, so track its timeout by physical keycode.
        if (!wasAlreadyPressed &&
            IsOneShotPhysicalKey(keyval) &&
            _pressedKeys.contains(keycode))
        {
            _oneShotKeyPressTimes[keycode] =
                std::chrono::steady_clock::now();
        }
    }

    return true;
}

void Program::ProcessKeyRelease(
    const guint keyval,
    const guint keycode
) const
{
    if (_replaySink->IsActive())
    {
        return;
    }

    // Alt keydowns are consumed by HandleHotkey and never forwarded.
    if (IsAltKey(keyval))
    {
        return;
    }

    // Only release keys that were actually forwarded on key-press. Use the
    // physical keycode because the logical keyval can change when modifiers
    // change between keydown and keyup.
    ReleasePhysicalKey(keycode);
}

void Program::PressPhysicalKeys(
    const guint physical,
    std::vector<EmulatedKey> keys
) const
{
    // Ignore repeats while the key is already active or queued as pressed.
    if (_queueActivePhysical.has_value() && _queueActivePhysical.value() == physical)
    {
        return;
    }

    const bool alreadyQueued = std::any_of(
        _keyEventQueue.begin(),
        _keyEventQueue.end(),
        [physical](const QueuedKeyEvent& event) {
            return event.physical == physical && event.down;
        }
    );

    if (alreadyQueued)
    {
        return;
    }

    _keyEventQueue.push_back(QueuedKeyEvent{physical, true, std::move(keys)});
    DrainKeyQueue();
}

void Program::ReleasePhysicalKey(const guint physical) const
{
    // Coalesce duplicate releases and drop releases for never-pressed keys.
    const bool active = _queueActivePhysical.has_value() && _queueActivePhysical.value() == physical;
    const bool queuedPress = std::any_of(
        _keyEventQueue.begin(),
        _keyEventQueue.end(),
        [physical](const QueuedKeyEvent& event) {
            return event.physical == physical && event.down;
        }
    );

    if (!active && !queuedPress)
    {
        return;
    }

    const bool alreadyQueued = std::any_of(
        _keyEventQueue.begin(),
        _keyEventQueue.end(),
        [physical](const QueuedKeyEvent& event) {
            return event.physical == physical && !event.down;
        }
    );

    if (alreadyQueued)
    {
        return;
    }

    _keyEventQueue.push_back(QueuedKeyEvent{physical, false, {}});
    DrainKeyQueue();
}

void Program::ApplyPressPhysicalKeys(
    const guint physical,
    std::vector<EmulatedKey> keys
) const
{
    if (_pressedKeys.contains(physical))
    {
        return;
    }

    for (const EmulatedKey key : keys)
    {
        auto& count = _keyPressCounts[key];

        // Only send KeyDown when the first source presses this key.
        if (count == 0)
        {
            _inputRecorder->Record(
                true,
                key,
                _emulator->GetEmulatedNanoseconds()
            );
            _emulator->OnKeyDown(key);
        }

        ++count;
    }

    _pressedKeys.emplace(physical, std::move(keys));
}

void Program::ForceReleasePhysicalKey(const guint physical) const
{
    const auto physicalIt = _pressedKeys.find(physical);

    if (physicalIt == _pressedKeys.end())
    {
        return;
    }

    // Release in reverse order (letter before Shift) so modifier row 16
    // doesn't drop early while the main key is still pending scan.
    for (auto it = physicalIt->second.rbegin(); it != physicalIt->second.rend(); ++it)
    {
        const EmulatedKey key = *it;
        const auto countIt = _keyPressCounts.find(key);

        if (countIt == _keyPressCounts.end())
        {
            continue;
        }

        if (countIt->second > 1)
        {
            --countIt->second;
        }
        else
        {
            // Only send KeyUp when the last source releases it.
            _inputRecorder->Record(
                false,
                key,
                _emulator->GetEmulatedNanoseconds()
            );
            _emulator->OnKeyUp(key);
            _keyPressCounts.erase(countIt);
        }
    }

    _pressedKeys.erase(physicalIt);
    _oneShotKeyPressTimes.erase(physical);
}

void Program::InjectVirtualKey(
    const VirtualKeySource source,
    const EmulatedKey key,
    const bool down
) const
{
    // Replay is the only source of emulated key events while it is active.
    if (_replaySink->IsActive())
    {
        return;
    }

    if (down)
    {
        PressVirtualKeys(source, { key });
    }
    else
    {
        ReleaseVirtualKey(source);
    }
}

void Program::PressVirtualKeys(
    const VirtualKeySource source,
    std::vector<EmulatedKey> keys
) const
{
    if (_pressedVirtualKeys.contains(source))
    {
        return;
    }

    for (const EmulatedKey key : keys)
    {
        auto& count = _keyPressCounts[key];

        // A physical key may already be holding this emulated key.
        if (count == 0)
        {
            _inputRecorder->Record(
                true,
                key,
                _emulator->GetEmulatedNanoseconds()
            );
            _emulator->OnKeyDown(key);
        }

        ++count;
    }

    _pressedVirtualKeys.emplace(source, std::move(keys));
}

void Program::ReleaseVirtualKey(const VirtualKeySource source) const
{
    const auto virtualIt = _pressedVirtualKeys.find(source);

    if (virtualIt == _pressedVirtualKeys.end())
    {
        return;
    }

    // Release in reverse order (letter before modifiers).
    for (auto it = virtualIt->second.rbegin(); it != virtualIt->second.rend(); ++it)
    {
        const EmulatedKey key = *it;
        const auto countIt = _keyPressCounts.find(key);

        if (countIt == _keyPressCounts.end())
        {
            continue;
        }

        if (countIt->second > 1)
        {
            --countIt->second;
        }
        else
        {
            _inputRecorder->Record(
                false,
                key,
                _emulator->GetEmulatedNanoseconds()
            );
            _emulator->OnKeyUp(key);
            _keyPressCounts.erase(countIt);
        }
    }

    _pressedVirtualKeys.erase(virtualIt);
}

void Program::ReleaseAllKeys() const
{
    // Release non-modifiers first so row-16 modifiers don't drop before a
    // pending main-key scan is observed.
    std::vector<EmulatedKey> keys;
    keys.reserve(_keyPressCounts.size());
    for (const auto& [key, count] : _keyPressCounts)
    {
        (void)count;
        keys.push_back(key);
    }

    std::sort(keys.begin(), keys.end(), [](const EmulatedKey a, const EmulatedKey b) {
        const auto isMod = [](const EmulatedKey k) {
            return k == CompucolorIIKey::Shift ||
                   k == CompucolorIIKey::Ctrl ||
                   k == CompucolorIIKey::Capslock ||
                   k == CompucolorIIKey::Repeat;
        };
        return isMod(a) < isMod(b);
    });

    for (const EmulatedKey key : keys)
    {
        _inputRecorder->Record(
            false,
            key,
            _emulator->GetEmulatedNanoseconds()
        );
        _emulator->OnKeyUp(key);
    }

    _keyEventQueue.clear();
    _queueActivePhysical.reset();
    _queueLastRelease = {};
    _pressedKeys.clear();
    _pressedVirtualKeys.clear();
    _keyPressCounts.clear();
    _oneShotKeyPressTimes.clear();

    // The panel's latched buttons must not stay highlighted after a focus
    // loss, replay transition or clean shutdown released the real keys.
    // GTK may already have destroyed child-window widgets during app shutdown;
    // still release emulated keys, but don't update the on-screen labels then.
    _gui->ResetOnScreenKeyboardModifiers(!_exiting);
}

void Program::DrainKeyQueue() const
{
    const auto now = std::chrono::steady_clock::now();

    while (!_keyEventQueue.empty())
    {
        // If a key is active, release it before pressing another key.
        if (_queueActivePhysical.has_value())
        {
            if (now - _queueActiveSince < MinKeyHoldTime)
            {
                break;
            }

            const auto releaseIt = std::find_if(
                _keyEventQueue.begin(),
                _keyEventQueue.end(),
                [this](const QueuedKeyEvent& event) {
                    return !event.down && event.physical == _queueActivePhysical.value();
                }
            );

            if (releaseIt == _keyEventQueue.end())
            {
                // No release queued yet; keep holding.
                break;
            }

            ForceReleasePhysicalKey(_queueActivePhysical.value());
            _queueActivePhysical.reset();
            _queueLastRelease = now;
            _keyEventQueue.erase(releaseIt);
            continue;
        }

        const QueuedKeyEvent event = _keyEventQueue.front();

        if (event.down)
        {
            if (_queueLastRelease.time_since_epoch().count() != 0 &&
                now - _queueLastRelease < MinKeyGapTime)
            {
                break;
            }

            _keyEventQueue.pop_front();
            ApplyPressPhysicalKeys(event.physical, event.keys);
            _queueActivePhysical = event.physical;
            _queueActiveSince = now;
            continue;
        }

        // Release for a key that is no longer active; just drop it.
        _keyEventQueue.pop_front();
        ForceReleasePhysicalKey(event.physical);
    }
}

void Program::ReleaseStuckOneShotKeys() const
{
    if (_oneShotKeyPressTimes.empty())
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    std::vector<guint> expired;

    for (const auto& [physical, pressedAt] : _oneShotKeyPressTimes)
    {
        if (now - pressedAt >= OneShotKeyTimeout)
        {
            expired.push_back(physical);
        }
    }

    for (const guint physical : expired)
    {
        ReleasePhysicalKey(physical);
    }
}

void Program::PressChord(const guint physical, const KeyChord& chord) const
{
    std::vector<EmulatedKey> keys;

    if (chord.shift)
    {
        keys.push_back(CompucolorIIKey::Shift);
    }

    keys.push_back(chord.key);

    PressPhysicalKeys(physical, std::move(keys));
}

bool Program::CanUseJoystickMouse() const
{
    return _settings->GetBool("joystick_enabled") &&
        !_replaySink->IsActive() &&
        !_gui->WantsMouse();
}

void Program::UpdateJoystick() const
{
    GtkWidget* display = _display->GetWidget();

    if (!CanUseJoystickMouse() || display == nullptr)
    {
        _joystickMapper.ReleaseFire();
        _emulator->SetJoystickState(0, 255, false);
        _gui->SetJoystickReadout(0, 255, false);
        return;
    }

    const auto viewport = LetterboxViewport(
        gtk_widget_get_width(display),
        gtk_widget_get_height(display)
    );
    const auto state = _joystickMapper.Sample(viewport);

    _emulator->SetJoystickState(state.x, state.y, state.fire);
    _gui->SetJoystickReadout(state.x, state.y, state.fire);
}

void Program::ApplyReplayEvent(
    const Compucolor::Impl::App::Replay::ReplayEvent& event
) const
{
    if (event.down)
    {
        _emulator->OnKeyDown(event.key);
    }
    else
    {
        _emulator->OnKeyUp(event.key);
    }
}

void Program::ApplyStartupReplayOptions()
{
    if (!_arguments.loadStatePath.empty())
    {
        _emulator->LoadState(_arguments.loadStatePath);
        _gui->ShowMessage("Loaded state from " + _arguments.loadStatePath);
    }

    if (!_arguments.replayBundlePath.empty())
    {
        const auto bundle = Compucolor::Impl::App::Replay::ReplayBundle::ParseFile(
            _arguments.replayBundlePath
        );

        // Replay owns the keyboard and joystick from here on; don't leave held
        // input behind.
        ReleaseAllKeys();
        _joystickMapper.ReleaseFire();

        _emulator->LoadState(bundle.State());
        _replaySink->Start(
            bundle,
            [this](const Compucolor::Impl::App::Replay::ReplayEvent& event) {
                ApplyReplayEvent(event);
            }
        );

        _gui->ShowMessage(
            "Replaying " + _arguments.replayBundlePath + " - live input paused"
        );
    }

    if (!_arguments.recordReplayPath.empty())
    {
        StartReplayRecording(_arguments.recordReplayPath);
    }
}

void Program::StartReplayRecording(const std::string& path)
{
    try
    {
        if (path.empty())
        {
            throw std::runtime_error("Replay bundle path is empty");
        }

        if (_inputRecorder->IsRecording())
        {
            throw std::runtime_error("Replay recording is already active");
        }

        if (_replaySink->IsActive())
        {
            throw std::runtime_error("Stop the active replay before recording");
        }

        _inputRecorder->Start(
            _emulator->GetState(),
            _emulator->GetEmulatedNanoseconds()
        );

        _recordingPath = path;
        _gui->ShowMessage("Recording replay to " + path);
    }
    catch (const std::exception& error)
    {
        _gui->ReportError(
            std::string("Unable to start replay recording: ") + error.what()
        );
    }
}

void Program::StopReplayRecording()
{
    if (!_inputRecorder->IsRecording())
    {
        return;
    }

    // Flush held keys so the bundle does not end mid-chord.
    ReleaseAllKeys();

    try
    {
        const auto bundle = _inputRecorder->BuildBundle(
            _emulator->GetEmulatedNanoseconds(),
            "cc2emu"
        );

        std::ofstream file(
            _recordingPath,
            std::ios::out | std::ios::trunc | std::ios::binary
        );

        if (!file.is_open())
        {
            throw std::runtime_error(
                "Unable to open " + _recordingPath + " for writing"
            );
        }

        file << boost::json::serialize(bundle.ToJson());

        if (!file.good())
        {
            throw std::runtime_error("Failed to write " + _recordingPath);
        }

        const std::string path = _recordingPath;

        _inputRecorder->Stop();
        _recordingPath.clear();
        _gui->ShowMessage("Saved replay bundle " + path);
    }
    catch (const std::exception& error)
    {
        _gui->ReportError(
            std::string("Unable to save replay bundle: ") + error.what()
        );
    }
}

bool Program::IsReplayRecording() const
{
    return _inputRecorder->IsRecording();
}

gboolean Program::OnHousekeeping(gpointer userData)
{
    auto* self = static_cast<Program*>(userData);

    if (self == nullptr || !self->_running)
    {
        return G_SOURCE_REMOVE;
    }

    self->DrainKeyQueue();
    self->ReleaseStuckOneShotKeys();
    self->UpdateJoystick();

    const auto progress = self->_replaySink->GetProgress();

    if (self->_wasReplayActive && !progress.active)
    {
        self->_gui->ShowMessage("Replay complete");
    }

    self->_wasReplayActive = progress.active;
    self->_gui->SetReplayState(
        self->_inputRecorder->IsRecording(),
        progress
    );

    if (self->_gui->ConsumeWindowChange())
    {
        self->ApplyWindowChange();
    }

    return G_SOURCE_CONTINUE;
}

gboolean Program::OnUiTick(gpointer userData)
{
    auto* self = static_cast<Program*>(userData);

    if (self == nullptr || !self->_running)
    {
        return G_SOURCE_REMOVE;
    }

    self->_gui->Update();
    (void)self->_settings->Save(self->_settingsPath);

    return G_SOURCE_CONTINUE;
}

gboolean Program::OnCloseRequest(GtkWindow* window, gpointer userData)
{
    (void)window;

    auto* self = static_cast<Program*>(userData);

    if (self != nullptr)
    {
        self->_gui->RequestQuit();
    }

    // The GUI may be waiting on an unsaved-disk prompt; keep the window alive
    // until the quit handler asks the application to stop.
    return TRUE;
}

void Program::OnActivate(GApplication* application, gpointer userData)
{
    (void)application;

    auto* self = static_cast<Program*>(userData);

    if (self == nullptr || self->_window == nullptr)
    {
        return;
    }

    gtk_window_present(GTK_WINDOW(self->_window));
    self->_gui->FocusDisplay();
}

gboolean Program::OnKeyPressed(
    GtkEventControllerKey* controller,
    const guint keyval,
    const guint keycode,
    const GdkModifierType state,
    gpointer userData
)
{
    (void)controller;

    auto* self = static_cast<Program*>(userData);

    if (self == nullptr)
    {
        return FALSE;
    }

    return self->ProcessKeyPress(keyval, keycode, state) ? TRUE : FALSE;
}

gboolean Program::OnKeyReleased(
    GtkEventControllerKey* controller,
    const guint keyval,
    const guint keycode,
    const GdkModifierType state,
    gpointer userData
)
{
    (void)controller;
    (void)state;

    auto* self = static_cast<Program*>(userData);

    if (self != nullptr)
    {
        self->ProcessKeyRelease(keyval, keycode);
    }

    return TRUE;
}

void Program::OnMotion(
    GtkEventControllerMotion* controller,
    const double x,
    const double y,
    gpointer userData
)
{
    (void)controller;

    auto* self = static_cast<Program*>(userData);

    if (self == nullptr)
    {
        return;
    }

    if (self->_settings->GetBool("joystick_enabled") &&
        !self->_replaySink->IsActive())
    {
        self->_joystickMapper.SetPointer(
            static_cast<int>(x),
            static_cast<int>(y)
        );
    }
}

void Program::OnClickPressed(
    GtkGestureClick* gesture,
    const int pressCount,
    const double x,
    const double y,
    gpointer userData
)
{
    (void)pressCount;
    (void)x;
    (void)y;

    // Don't claim the sequence; claiming can block motion updates.
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_DENIED);

    auto* self = static_cast<Program*>(userData);

    if (self == nullptr ||
        gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture)) !=
            GDK_BUTTON_PRIMARY)
    {
        return;
    }

    if (self->CanUseJoystickMouse())
    {
        self->_joystickMapper.SetFire(true);
    }
    else
    {
        self->_joystickMapper.ReleaseFire();
    }
}

void Program::OnClickReleased(
    GtkGestureClick* gesture,
    const int pressCount,
    const double x,
    const double y,
    gpointer userData
)
{
    (void)pressCount;
    (void)x;
    (void)y;
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_DENIED);

    auto* self = static_cast<Program*>(userData);

    if (self == nullptr ||
        gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture)) !=
            GDK_BUTTON_PRIMARY)
    {
        return;
    }

    self->_joystickMapper.ReleaseFire();
}

void Program::OnFocusLeave(
    GtkEventControllerFocus* controller,
    gpointer userData
)
{
    (void)controller;

    auto* self = static_cast<Program*>(userData);

    if (self == nullptr)
    {
        return;
    }

    self->ReleaseAllKeys();
    self->_joystickMapper.ReleaseFire();
    self->UpdateJoystick();
}

int Program::Run()
{
    try
    {
        // The facade keeps its keep-alive thread running until Stop(), but does
        // not return until the emulator has finished loading the ROM and
        // starting devices.
        _emulator->Start();
    }
    catch (const std::exception& error)
    {
        _gui->ReportError(std::string("Unable to start emulator: ") + error.what());
        return EXIT_FAILURE;
    }

    try
    {
        // State loads must happen after initialization, otherwise the startup
        // reset would overwrite the replay state and timing.
        ApplyStartupReplayOptions();
    }
    catch (const std::exception& error)
    {
        _gui->ReportError(
            std::string("Unable to apply startup options: ") + error.what()
        );
    }

    _running = true;
    gtk_window_present(GTK_WINDOW(_window));

    _housekeepingTimer = g_timeout_add(16, OnHousekeeping, this);
    _uiTimer = g_timeout_add(250, OnUiTick, this);

    const int status = g_application_run(
        G_APPLICATION(_application),
        0,
        nullptr
    );

    _running = false;
    _exiting = true;

    if (_housekeepingTimer != 0)
    {
        g_source_remove(_housekeepingTimer);
        _housekeepingTimer = 0;
    }

    if (_uiTimer != 0)
    {
        g_source_remove(_uiTimer);
        _uiTimer = 0;
    }

    // Release keys before writing the bundle so held keys produce matching
    // KeyUp events.
    ReleaseAllKeys();
    _joystickMapper.ReleaseFire();
    UpdateJoystick();

    if (_inputRecorder->IsRecording())
    {
        StopReplayRecording();
    }

    _replaySink->Stop();
    _emulator->Stop();
    _display->Close();
    _gui->Shutdown();

    if (_window != nullptr)
    {
        gtk_window_destroy(GTK_WINDOW(_window));
        _window = nullptr;
    }

    if (!_settings->Save(_settingsPath))
    {
        std::cerr << "Warning: failed to save settings to " << _settingsPath << '\n';
    }

    return status == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
