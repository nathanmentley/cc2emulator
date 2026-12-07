
#include "Program.h"

#include "Hotkeys.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <utility>

using std::optional;
using std::shared_ptr;
using std::make_shared;
using std::make_unique;

using sf::Event;
using sf::RenderWindow;
using sf::Vector2u;
using sf::VideoMode;

using Compucolor::Common::PluginManager;

using Compucolor::Logger::LogLevel;
using Compucolor::Logger::ConsoleLoggerProvider;

using Compucolor::Keyboard::CompucolorIIKey;

using Compucolor::Impl::App::Sfml::HotkeyAction;
using Compucolor::Impl::App::Sfml::IsAltKey;
using Compucolor::Impl::App::Sfml::MatchHotkey;
using Compucolor::Impl::App::Sfml::Program;
using Compucolor::Impl::App::Sfml::ThemeFromInt;

namespace
{
    constexpr auto OneShotKeyTimeout = std::chrono::milliseconds(200);

    bool IsOneShotPhysicalKey(const sf::Keyboard::Key key)
    {
        // Left Super/Windows is mapped to the CC2 AUTO command.
        return key == sf::Keyboard::Key::LSystem;
    }
}

Program::Program(ProgramArguments arguments):
    _settingsPath(Settings::DefaultPath()),
    _arguments(std::move(arguments)),
    _settings(LoadSettings(_settingsPath)),
    _window(CreateWindow(*_settings)),
    _loggerProvider(make_shared<ConsoleLoggerProvider>(LogLevel::Debug)),
    _configuration(make_shared<Configuration>()),
    _display(make_shared<Display>(_window)),
    _audio(make_shared<AudioOutput>()),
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
    _debugMonitor(make_shared<DebugMonitor>(_manager->GetMemory())),
    _jsonlSink(
        _arguments.traceJsonlPath.empty()
            ? nullptr
            : make_shared<JsonlDebugSink>(
                _arguments.traceJsonlPath,
                _arguments.traceFilters
            )
    ),
    _debugHub(make_shared<DebugHub>()),
    _inputRecorder(make_shared<Compucolor::Impl::App::Replay::InputRecorder>()),
    _replaySink(make_shared<Compucolor::Impl::App::Replay::ReplayInputSink>()),
    _emulator(make_unique<CompucolorEmulatorProcessor>(
        _manager->GetCompucolor(),
        _debugHub
    )),
    _gui(make_unique<Gui>(
        _window,
        _settings,
        *_emulator,
        _debugMonitor,
        _debugHub,
        _display,
        _audio
    )),
    _keyboardTranslator(make_unique<KeyboardTranslator>())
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
    _display->SetCrtLayers(
        _settings->GetBool("crt_scanlines"),
        _settings->GetBool("crt_fuzz"),
        _settings->GetBool("crt_vignette"),
        _settings->GetBool("crt_glow")
    );

    _gui->SetQuitHandler([window = _window] { window->close(); });
    _gui->SetReplayHandlers(
        [this](const std::string& path) { StartReplayRecording(path); },
        [this] { StopReplayRecording(); }
    );
    _gui->SetVirtualKeyHandler(
        [this](std::uint32_t source, EmulatedKey key, bool down) {
            InjectVirtualKey(source, key, down);
        }
    );

    (void)_gui->Init();
    _gui->ApplyStartupSettings();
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

std::shared_ptr<Compucolor::Impl::App::Sfml::Settings>
Program::LoadSettings(const std::string& path)
{
    auto settings = make_shared<Settings>();
    settings->Load(path);

    return settings;
}

std::shared_ptr<RenderWindow>
Program::CreateWindow(const Settings& settings)
{
    const auto scale = static_cast<unsigned int>(
        std::clamp(settings.GetInt("window_scale"), 1, 8)
    );

    const char* title = "Compucolor II Emulator";

    if (settings.GetBool("fullscreen"))
    {
        return make_shared<RenderWindow>(
            VideoMode::getDesktopMode(),
            title,
            sf::Style::Default,
            sf::State::Fullscreen
        );
    }

    return make_shared<RenderWindow>(
        VideoMode(Vector2u(384 * scale, 256 * scale)),
        title
    );
}

void Program::RecreateWindow() const
{
    const auto scale = static_cast<unsigned int>(
        std::clamp(_settings->GetInt("window_scale"), 1, 8)
    );

    const char* title = "Compucolor II Emulator";

    // A recreated window may lose keyboard focus.
    // Release all physical keys before replacing the window.
    ReleaseAllKeys();
    _joystickMapper.ReleaseFire();
    UpdateJoystick();

    // ImGui holds GL resources tied to the old window context.
    _gui->Shutdown();

    if (_settings->GetBool("fullscreen"))
    {
        _window->create(
            VideoMode::getDesktopMode(),
            title,
            sf::Style::Default,
            sf::State::Fullscreen
        );
    }
    else
    {
        _window->create(
            VideoMode(Vector2u(384 * scale, 256 * scale)),
            title
        );
    }

    (void)_gui->Init();
}

bool Program::HandleHotkey(const Event::KeyPressed& pressed) const
{
    const bool hostModifier = pressed.alt || IsAltKey(pressed.code);

    if (!hostModifier)
    {
        return false;
    }

    // Alt is host-only. While ImGui owns the keyboard, swallow it without
    // dispatching a shortcut so typing in a settings field cannot change the
    // emulator configuration.
    if (_gui->WantsKeyboard())
    {
        return true;
    }

    const auto action = MatchHotkey(pressed.code, pressed.shift);

    if (action && !pressed.control && !pressed.system)
    {
        DispatchHotkey(*action);
    }

    // Consume the Alt key itself and any unbound Alt chord: neither may reach
    // the emulated Compucolor keyboard.
    return true;
}

void Program::DispatchHotkey(const HotkeyAction action) const
{
    switch (action)
    {
        case HotkeyAction::Fullscreen:
            _settings->SetBool("fullscreen", !_settings->GetBool("fullscreen"));
            RecreateWindow();
            return;

        case HotkeyAction::Scale1:
        case HotkeyAction::Scale2:
        case HotkeyAction::Scale3:
        case HotkeyAction::Scale4:
        {
            const int scale =
                static_cast<int>(action) - static_cast<int>(HotkeyAction::Scale1) + 1;

            _settings->SetInt("window_scale", scale);
            _settings->SetBool("fullscreen", false);
            RecreateWindow();
            return;
        }

        case HotkeyAction::SmoothScaling:
        {
            const bool smooth = !_settings->GetBool("smooth_scaling");
            _settings->SetBool("smooth_scaling", smooth);
            _display->SetSmooth(smooth);
            return;
        }

        case HotkeyAction::CrtEffects:
            _gui->ToggleCrtEffects();
            return;

        case HotkeyAction::Sound:
            _gui->ToggleSound();
            return;

        case HotkeyAction::ToggleMenu:
            _gui->ToggleMenu();
            return;

        case HotkeyAction::Screenshot:
            _gui->SaveScreenshot();
            return;

        case HotkeyAction::SaveState:
            _gui->OpenSaveStateBrowser();
            return;

        case HotkeyAction::LoadState:
            _gui->OpenLoadStateBrowser();
            return;

        case HotkeyAction::ToggleReplayRecording:
            _gui->ToggleReplayRecording();
            return;

        case HotkeyAction::Pause:
            _gui->TogglePause();
            return;

        case HotkeyAction::RealSpeed:
            _gui->ToggleRealSpeed();
            return;

        case HotkeyAction::DiskPanel:
            _gui->ToggleDiskPanel();
            return;

        case HotkeyAction::OnScreenKeyboard:
            _gui->ToggleOnScreenKeyboard();
            return;

        case HotkeyAction::Joystick:
            _gui->ToggleJoystick();
            return;

        case HotkeyAction::TraceRecording:
            _gui->ToggleTraceRecording();
            return;

        case HotkeyAction::ClearTraces:
            _gui->ClearTraces();
            return;

        case HotkeyAction::CpuDebug:
            _gui->ToggleCpuDebug();
            return;

        case HotkeyAction::Preferences:
            _gui->ShowPreferences();
            return;

        case HotkeyAction::KeyboardHelp:
            _gui->ShowKeyboardHelp();
            return;

        case HotkeyAction::About:
            _gui->ShowAbout();
            return;

        case HotkeyAction::Quit:
            _gui->RequestQuit();
            return;
    }
}

void Program::PressPhysicalKeys(
    const sf::Keyboard::Key physical,
    std::vector<EmulatedKey> keys
) const
{
    // Ignore repeated KeyPressed events for an already-held physical key.
    if (_pressedKeys.contains(physical))
    {
        return;
    }

    for (const EmulatedKey key : keys)
    {
        auto& count = _keyPressCounts[key];

        // Only send KeyDown when the first physical source presses this key.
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

    if (IsOneShotPhysicalKey(physical))
    {
        _oneShotKeyPressTimes[physical] = std::chrono::steady_clock::now();
    }
}

void Program::ReleasePhysicalKey(const sf::Keyboard::Key physical) const
{
    const auto physicalIt = _pressedKeys.find(physical);

    if (physicalIt == _pressedKeys.end())
    {
        return;
    }

    for (const EmulatedKey key : physicalIt->second)
    {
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
            // Only send KeyUp when the last physical source releases it.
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

    for (const EmulatedKey key : virtualIt->second)
    {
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
    // Every key in this map is currently logically pressed in the emulator.
    for (const auto& [key, count] : _keyPressCounts)
    {
        (void)count;
        _inputRecorder->Record(
            false,
            key,
            _emulator->GetEmulatedNanoseconds()
        );
        _emulator->OnKeyUp(key);
    }

    _pressedKeys.clear();
    _pressedVirtualKeys.clear();
    _keyPressCounts.clear();
    _oneShotKeyPressTimes.clear();

    // The panel's latched buttons must not stay highlighted after a focus
    // loss, replay transition or clean shutdown released the real keys.
    _gui->ResetOnScreenKeyboardModifiers();
}

void Program::ReleaseStuckOneShotKeys() const
{
    if (_oneShotKeyPressTimes.empty())
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    std::vector<sf::Keyboard::Key> expired;

    for (const auto& [physical, pressedAt] : _oneShotKeyPressTimes)
    {
        if (now - pressedAt >= OneShotKeyTimeout)
        {
            expired.push_back(physical);
        }
    }

    for (const sf::Keyboard::Key physical : expired)
    {
        ReleasePhysicalKey(physical);
    }
}

void Program::PressChord(
    const sf::Keyboard::Key physical,
    const KeyChord& chord
) const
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
    if (!CanUseJoystickMouse())
    {
        _joystickMapper.ReleaseFire();
        _emulator->SetJoystickState(0, 255, false);
        _gui->SetJoystickReadout(0, 255, false);
        return;
    }

    const auto size = _window->getSize();
    const auto viewport = Compucolor::Impl::App::Sfml::LetterboxViewport(
        static_cast<int>(size.x),
        static_cast<int>(size.y)
    );
    const auto state = _joystickMapper.Sample(viewport);

    _emulator->SetJoystickState(state.x, state.y, state.fire);
    _gui->SetJoystickReadout(state.x, state.y, state.fire);
}

void Program::ProcessEvent(const Event& event) const
{
    _gui->ProcessEvent(event);

    if (event.is<Event::Closed>())
    {
        ReleaseAllKeys();
        _joystickMapper.ReleaseFire();
        UpdateJoystick();
        _gui->RequestQuit();
        return;
    }

    // SFML does not guarantee that we will receive KeyReleased events
    // for keys held when the window loses focus.
    if (event.is<Event::FocusLost>())
    {
        ReleaseAllKeys();
        _joystickMapper.ReleaseFire();
        UpdateJoystick();
        return;
    }

    if (event.is<Event::KeyPressed>())
    {
        const auto* pressed = event.getIf<Event::KeyPressed>();

        if (HandleHotkey(*pressed))
        {
            return;
        }

        // Don't forward new keyboard input while the GUI wants it.
        // Existing keys are still released below, regardless of GUI focus.
        if (_gui->WantsKeyboard())
        {
            return;
        }

        // Replay is the only source of emulated key events while it is active.
        // Host hotkeys and GUI navigation above this point still work.
        if (_replaySink->IsActive())
        {
            return;
        }

        // Shift is part of the chord resolved from the typed character below.
        // Forwarding it here as well would double-apply it: PC Shift+Semicolon
        // resolves to ':', but CC2 Shift+Colon is '*'.
        if (pressed->code == sf::Keyboard::Key::LShift ||
            pressed->code == sf::Keyboard::Key::RShift)
        {
            return;
        }

        // Digits and punctuation go through their character so PC symbols
        // land on the matching CC2 keys.
        if (const optional<char> character =
            KeyboardTranslator::ToAscii(pressed->code, pressed->shift))
        {
            if (const optional<KeyChord> chord =
                AsciiKeyMap::Lookup(character.value()))
            {
                PressChord(pressed->code, chord.value());
            }

            return;
        }

        if (const optional<CompucolorIIKey> key =
            KeyboardTranslator::ConvertKey(pressed->code))
        {
            PressPhysicalKeys(
                pressed->code,
                { key.value() }
            );
        }

        return;
    }

    if (event.is<Event::KeyReleased>())
    {
        if (_replaySink->IsActive())
        {
            return;
        }

        const auto* released = event.getIf<Event::KeyReleased>();

        // Alt keydowns are consumed by HandleHotkey and never forwarded.
        if (IsAltKey(released->code))
        {
            return;
        }

        // Only release keys that we actually forwarded on KeyPressed.
        // This also works if the GUI has since taken keyboard focus.
        ReleasePhysicalKey(released->code);

        return;
    }

    if (event.is<Event::MouseMoved>())
    {
        // Track the pointer while the UI is open, but never feed replay. The
        // state is only published by UpdateJoystick() when capture allows it.
        if (_settings->GetBool("joystick_enabled") && !_replaySink->IsActive())
        {
            const auto* moved = event.getIf<Event::MouseMoved>();
            _joystickMapper.SetPointer(moved->position.x, moved->position.y);
        }

        return;
    }

    if (event.is<Event::MouseButtonPressed>())
    {
        const auto* pressed = event.getIf<Event::MouseButtonPressed>();

        if (pressed->button == sf::Mouse::Button::Left)
        {
            if (CanUseJoystickMouse())
            {
                _joystickMapper.SetFire(true);
            }
            else
            {
                _joystickMapper.ReleaseFire();
            }
        }

        return;
    }

    if (event.is<Event::MouseButtonReleased>())
    {
        const auto* released = event.getIf<Event::MouseButtonReleased>();

        if (released->button == sf::Mouse::Button::Left)
        {
            _joystickMapper.ReleaseFire();
        }

        return;
    }
}

void Program::ApplyReplayEvent(const Compucolor::Impl::App::Replay::ReplayEvent& event) const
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

        // Replay owns the keyboard and joystick from here on; don't leave held input behind.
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
        _gui->ReportError(std::string("Unable to start replay recording: ") + error.what());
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

        std::ofstream file(_recordingPath, std::ios::out | std::ios::trunc | std::ios::binary);

        if (!file.is_open())
        {
            throw std::runtime_error("Unable to open " + _recordingPath + " for writing");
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
        _gui->ReportError(std::string("Unable to save replay bundle: ") + error.what());
    }
}

bool Program::IsReplayRecording() const
{
    return _inputRecorder->IsRecording();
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
        _gui->ReportError(std::string("Unable to apply startup options: ") + error.what());
    }

    sf::Clock frameClock;

    while (_window->isOpen())
    {
        while (optional<Event> event = _window->pollEvent())
        {
            if (event.has_value())
            {
                ProcessEvent(event.value());
            }
        }

        ReleaseStuckOneShotKeys();
        UpdateJoystick();

        const auto progress = _replaySink->GetProgress();

        if (_wasReplayActive && !progress.active)
        {
            _gui->ShowMessage("Replay complete");
        }

        _wasReplayActive = progress.active;
        _gui->SetReplayState(_inputRecorder->IsRecording(), progress);

        const sf::Time elapsed = frameClock.restart();

        _gui->BeginFrame(elapsed);
        _display->Render([this] { _gui->Render(); });

        if (_gui->ConsumeWindowChange())
        {
            RecreateWindow();
        }
    }

    // Release keys before writing the bundle so held keys produce matching KeyUp events.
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

    _settings->Save(_settingsPath);

    return EXIT_SUCCESS;
}
