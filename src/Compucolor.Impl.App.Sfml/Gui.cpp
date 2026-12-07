#include "Gui.h"

#include "Hotkeys.h"
#include "OnScreenKeyMap.h"

#include <Compucolor/App/DebugDisassembler.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <exception>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>
#include <system_error>

#include <imgui.h>
#include <imgui-SFML.h>

using Compucolor::Keyboard::CompucolorIIKey;

using Compucolor::Impl::App::Sfml::Gui;
using Compucolor::Impl::App::Sfml::HotkeyAction;
using Compucolor::Impl::App::Sfml::IsLatchedOnScreenModifier;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardModel;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardModelName;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardSize;
using Compucolor::Impl::App::Sfml::OnScreenKeyboardSizeName;
using Compucolor::Impl::App::Sfml::OnScreenKeyRows;
using Compucolor::Impl::App::Sfml::ParseOnScreenKeyboardModel;
using Compucolor::Impl::App::Sfml::ParseOnScreenKeyboardSize;
using Compucolor::Impl::App::Sfml::ScaleHotkey;
using Compucolor::Impl::App::Sfml::Shortcut;

namespace fs = std::filesystem;

namespace
{
    constexpr const char* BrowserPopup = "Select File";
    constexpr const char* UnsavedPopup = "Unsaved Changes";
    constexpr const char* ErrorPopup = "Error";
    constexpr const char* DiskExtension = ".ccvf";
    constexpr const char* ReplayExtension = ".json";
    constexpr const char* StateExtension = ".json";
    constexpr const char* ReplayFileNameSuffix = ".cc2replay.json";

    // Virtual sources only need to be unique within Program's virtual-key map.
    // Keeping latches and one-shot taps in separate ranges avoids collisions.
    constexpr std::uint32_t LatchSourceBase = 0x0000'1000u;
    constexpr std::uint32_t TapSourceBase = 0x0000'2000u;
}


void ApplyUiTheme(ImGuiStyle& style)
{
    using Color = ImVec4;

    // Slate/steel chrome with one restrained blue accent. The CRT palette
    // themes in Display.h recolor the emulated screen, not this overlay.
    // Geometry: compact instrument panel, readable from 1x to 4x.
    style.WindowPadding = ImVec2(12.f, 9.f);
    style.FramePadding = ImVec2(9.f, 6.f);
    style.CellPadding = ImVec2(8.f, 6.f);
    style.ItemSpacing = ImVec2(8.f, 7.f);
    style.ItemInnerSpacing = ImVec2(6.f, 5.f);
    style.IndentSpacing = 20.f;
    style.ScrollbarSize = 12.f;
    style.GrabMinSize = 8.f;

    style.WindowRounding = 6.f;
    style.ChildRounding = 5.f;
    style.FrameRounding = 4.f;
    style.PopupRounding = 6.f;
    style.ScrollbarRounding = 6.f;
    style.GrabRounding = 4.f;
    style.TabRounding = 4.f;

    style.WindowBorderSize = 1.f;
    style.ChildBorderSize = 1.f;
    style.PopupBorderSize = 1.f;
    style.FrameBorderSize = 1.f;
    style.TabBorderSize = 0.f;

    style.WindowTitleAlign = ImVec2(0.f, 0.5f);
    style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
    style.SelectableTextAlign = ImVec2(0.f, 0.5f);

    style.SeparatorTextBorderSize = 1.f;
    style.SeparatorTextAlign = ImVec2(0.f, 0.5f);
    style.SeparatorTextPadding = ImVec2(8.f, 4.f);

    const Color canvas = Color(0.071f, 0.086f, 0.106f, 1.f);
    const Color panel = Color(0.102f, 0.125f, 0.153f, 1.f);
    const Color raised = Color(0.137f, 0.169f, 0.208f, 1.f);
    const Color hovered = Color(0.176f, 0.220f, 0.271f, 1.f);
    const Color border = Color(0.212f, 0.267f, 0.325f, 1.f);
    const Color subtleBorder = Color(0.165f, 0.208f, 0.259f, 1.f);

    const Color text = Color(0.910f, 0.929f, 0.949f, 1.f);
    const Color muted = Color(0.604f, 0.659f, 0.714f, 1.f);

    const Color accent = Color(0.243f, 0.557f, 0.816f, 1.f);
    const Color accentHover = Color(0.353f, 0.651f, 0.929f, 1.f);
    const Color accentActive = Color(0.184f, 0.482f, 0.753f, 1.f);
    const Color positive = Color(0.298f, 0.765f, 0.541f, 1.f);

    ImVec4* colors = style.Colors;

    colors[ImGuiCol_Text] = text;
    colors[ImGuiCol_TextDisabled] = muted;

    colors[ImGuiCol_WindowBg] = canvas;
    colors[ImGuiCol_ChildBg] = canvas;
    colors[ImGuiCol_PopupBg] = panel;

    colors[ImGuiCol_Border] = border;
    colors[ImGuiCol_BorderShadow] = Color(0.f, 0.f, 0.f, 0.f);

    colors[ImGuiCol_FrameBg] = panel;
    colors[ImGuiCol_FrameBgHovered] = raised;
    colors[ImGuiCol_FrameBgActive] = hovered;

    colors[ImGuiCol_TitleBg] = canvas;
    colors[ImGuiCol_TitleBgActive] = panel;
    colors[ImGuiCol_TitleBgCollapsed] = canvas;
    colors[ImGuiCol_MenuBarBg] = panel;

    colors[ImGuiCol_ScrollbarBg] = canvas;
    colors[ImGuiCol_ScrollbarGrab] = raised;
    colors[ImGuiCol_ScrollbarGrabHovered] = border;
    colors[ImGuiCol_ScrollbarGrabActive] = accent;

    colors[ImGuiCol_CheckMark] = positive;
    colors[ImGuiCol_SliderGrab] = accent;
    colors[ImGuiCol_SliderGrabActive] = accentHover;

    colors[ImGuiCol_Button] = raised;
    colors[ImGuiCol_ButtonHovered] = hovered;
    colors[ImGuiCol_ButtonActive] = accentActive;

    colors[ImGuiCol_Header] = raised;
    colors[ImGuiCol_HeaderHovered] = hovered;
    colors[ImGuiCol_HeaderActive] = Color(accent.x, accent.y, accent.z, 0.35f);

    colors[ImGuiCol_Separator] = border;
    colors[ImGuiCol_SeparatorHovered] = accent;
    colors[ImGuiCol_SeparatorActive] = accentHover;

    colors[ImGuiCol_ResizeGrip] = Color(accent.x, accent.y, accent.z, 0.20f);
    colors[ImGuiCol_ResizeGripHovered] = accent;
    colors[ImGuiCol_ResizeGripActive] = accentHover;

    colors[ImGuiCol_Tab] = canvas;
    colors[ImGuiCol_TabHovered] = hovered;
    colors[ImGuiCol_TabActive] = panel;
    colors[ImGuiCol_TabUnfocused] = canvas;
    colors[ImGuiCol_TabUnfocusedActive] = raised;

    colors[ImGuiCol_PlotLines] = positive;
    colors[ImGuiCol_PlotLinesHovered] = accent;
    colors[ImGuiCol_PlotHistogram] = accent;
    colors[ImGuiCol_PlotHistogramHovered] = accentHover;

    colors[ImGuiCol_TableHeaderBg] = raised;
    colors[ImGuiCol_TableBorderStrong] = border;
    colors[ImGuiCol_TableBorderLight] = subtleBorder;
    colors[ImGuiCol_TableRowBg] = Color(0.f, 0.f, 0.f, 0.f);
    colors[ImGuiCol_TableRowBgAlt] = Color(1.f, 1.f, 1.f, 0.02f);

    colors[ImGuiCol_TextSelectedBg] = Color(accent.x, accent.y, accent.z, 0.32f);
    colors[ImGuiCol_DragDropTarget] = accent;

    colors[ImGuiCol_NavHighlight] = accent;
    colors[ImGuiCol_NavWindowingHighlight] = accent;
    colors[ImGuiCol_NavWindowingDimBg] = Color(0.f, 0.f, 0.f, 0.55f);
    colors[ImGuiCol_ModalWindowDimBg] = Color(0.f, 0.f, 0.f, 0.70f);
}


Gui::Gui(
    std::shared_ptr<sf::RenderWindow> window,
    std::shared_ptr<Settings> settings,
    Compucolor::CompucolorEmulatorProcessor& emulator,
    std::shared_ptr<DebugMonitor> debug,
    std::shared_ptr<DebugHub> debugHub,
    std::shared_ptr<Display> display,
    std::shared_ptr<AudioOutput> audio
):
    _window(std::move(window)),
    _settings(std::move(settings)),
    _emulator(emulator),
    _debug(std::move(debug)),
    _debugHub(std::move(debugHub)),
    _display(std::move(display)),
    _audio(std::move(audio)),
    _debugRecording(_debugHub && _debugHub->IsEnabled())
{
}

bool Gui::Init()
{
    _ready = ImGui::SFML::Init(*_window);
    _uiScale = 0.f;

    if (_ready)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
    }
    else
    {
        std::cerr << "Unable to initialize the GUI overlay\n";
    }

    return _ready;
}

void Gui::Shutdown()
{
    if (_ready)
    {
        // Without this the window keeps a freed X cursor and recreating it raises BadCursor.
        if (!_arrowCursor)
        {
            _arrowCursor = sf::Cursor::createFromSystem(sf::Cursor::Type::Arrow);
        }

        if (_arrowCursor)
        {
            _window->setMouseCursor(*_arrowCursor);
        }

        ImGui::SFML::Shutdown();
        _ready = false;
    }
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

void Gui::SetReplayState(
    const bool recording,
    const Compucolor::Impl::App::Replay::ReplayProgress& progress
)
{
    _replayRecording = recording;
    _replayProgress = progress;
}

void Gui::ReportError(const std::string& message)
{
    _errorMessage = message;
}

void Gui::ShowMessage(const std::string& message)
{
    ShowStatus(message);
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
    _emulator.SetJoystickEnabled(_settings->GetBool("joystick_enabled"));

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

void Gui::SetSoundEnabled(const bool enabled)
{
    _settings->SetBool("sound_enabled", enabled);

    if (_audio)
    {
        _audio->SetEnabled(enabled);
    }

    ShowStatus(enabled ? "Sound enabled" : "Sound muted");
}

void Gui::SetSoundVolume(const int volume)
{
    const int clamped = std::clamp(volume, 0, 100);
    _settings->SetInt("sound_volume", clamped);

    if (_audio)
    {
        _audio->SetVolume(static_cast<float>(clamped) / 100.0f);
    }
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
}

void Gui::SetCrtEffects(const bool enabled)
{
    _settings->SetBool("crt_effects", enabled);
    ApplyCrtSettings();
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
}

void Gui::TogglePause()
{
    SetPaused(!_emulator.IsPaused());
}

void Gui::SetRealSpeed(const bool enabled)
{
    _emulator.SetSpeedRegulated(enabled);
    _settings->SetBool("speed_regulated", enabled);
}

void Gui::ToggleRealSpeed()
{
    SetRealSpeed(!_emulator.IsSpeedRegulated());
}

void Gui::ToggleDiskPanel()
{
    _showDiskPanel = !_showDiskPanel;
}

void Gui::SetJoystickEnabled(const bool enabled)
{
    _settings->SetBool("joystick_enabled", enabled);
    _emulator.SetJoystickEnabled(enabled);
    ShowStatus(std::string("Joystick emulation ") + (enabled ? "enabled" : "disabled"));
}

void Gui::ToggleJoystick()
{
    SetJoystickEnabled(!_settings->GetBool("joystick_enabled"));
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
    if (_showKeyboardPanel)
    {
        ResetOnScreenKeyboardModifiers();
    }

    _showKeyboardPanel = !_showKeyboardPanel;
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
}

void Gui::SetOnScreenKeyboardSize(const OnScreenKeyboardSize size)
{
    if (ParseOnScreenKeyboardSize(_settings->GetString("onscreen_keyboard_size")) == size)
    {
        return;
    }

    _settings->SetString("onscreen_keyboard_size", OnScreenKeyboardSizeName(size));
}

void Gui::ResetOnScreenKeyboardModifiers()
{
    if (!_injectVirtualKey)
    {
        _latchedVirtualKeys.clear();
        return;
    }

    for (const CompucolorIIKey key : _latchedVirtualKeys)
    {
        _injectVirtualKey(LatchSourceBase + static_cast<std::uint32_t>(key), key, false);
    }

    _latchedVirtualKeys.clear();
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
    _showCpuDebug = !_showCpuDebug;
}

void Gui::ShowPreferences()
{
    _showSettings = true;
}

void Gui::ShowKeyboardHelp()
{
    _showKeys = true;
}

void Gui::ShowAbout()
{
    _showAbout = true;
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
        _errorMessage = std::string("Unable to save state: ") + error.what();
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
        _errorMessage = std::string("Unable to load state: ") + error.what();
    }
}

void Gui::ProcessEvent(const sf::Event& event)
{
    if (_ready)
    {
        ImGui::SFML::ProcessEvent(*_window, event);
    }
}

bool Gui::WantsKeyboard() const
{
    return _ready && ImGui::GetIO().WantCaptureKeyboard;
}

bool Gui::WantsMouse() const
{
    return _ready && ImGui::GetIO().WantCaptureMouse;
}

void Gui::UpdateScale()
{
    // Quarter steps avoid rebuilding the style on every pixel of a resize.
    const float height = static_cast<float>(_window->getSize().y);
    const float scale = std::clamp(
        std::round(height / 360.f * 4.f) / 4.f,
        1.f,
        4.f
    );

    if (scale == _uiScale)
    {
        return;
    }

    _uiScale = scale;

    ImGuiStyle style;
    ApplyUiTheme(style);

    style.ScaleAllSizes(scale);
    ImGui::GetStyle() = style;

    ImGui::GetIO().FontGlobalScale = scale;
}

void Gui::BeginFrame(const sf::Time elapsed)
{
    if (!_ready)
    {
        return;
    }

    UpdateScale();
    ImGui::SFML::Update(*_window, elapsed);

    DrawMenu();

    if (_showDiskPanel && _menuVisible)
    {
        DrawDiskPanel();
    }

    if (_showKeyboardPanel)
    {
        DrawOnScreenKeyboard();
    }

    DrawSettings();
    DrawKeyHelp();
    DrawAbout();
    DrawDebugWindows();

    if (_openBrowser)
    {
        ImGui::OpenPopup(BrowserPopup);
        _openBrowser = false;
    }

    if (_openUnsaved)
    {
        ImGui::OpenPopup(UnsavedPopup);
        _openUnsaved = false;
    }

    if (!_errorMessage.empty() && !ImGui::IsPopupOpen(ErrorPopup))
    {
        ImGui::OpenPopup(ErrorPopup);
    }

    DrawBrowser();
    DrawUnsavedPrompt();
    DrawError();
    DrawStatus();
}

void Gui::ShowStatus(const std::string& message)
{
    _status = message;
    _statusUntil = std::chrono::steady_clock::now() + std::chrono::seconds(3);
}

void Gui::DrawStatus()
{
    if (_status.empty() || std::chrono::steady_clock::now() >= _statusUntil)
    {
        return;
    }

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::SetNextWindowPos(
        ImVec2(8.f * _uiScale, ImGui::GetIO().DisplaySize.y - 8.f * _uiScale),
        ImGuiCond_Always,
        ImVec2(0.f, 1.f)
    );
    ImGui::SetNextWindowBgAlpha(0.9f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f * _uiScale, 6.f * _uiScale));

    if (ImGui::Begin("##status", nullptr, flags))
    {
        ImGui::TextUnformatted(_status.c_str());
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

void Gui::DrawMenuStatus()
{
    struct Chip {
        std::string text;
        ImVec4 color;
    };

    std::vector<Chip> chips;

    if (_emulator.IsPaused())
    {
        chips.push_back({"PAUSED", ImVec4(1.0f, 0.78f, 0.25f, 1.0f)});
    }

    if (!_emulator.IsSpeedRegulated())
    {
        chips.push_back({"UNREGULATED", ImVec4(0.40f, 0.85f, 1.0f, 1.0f)});
    }

    if (!_settings->GetBool("sound_enabled"))
    {
        chips.push_back({"SOUND OFF", ImVec4(0.75f, 0.75f, 0.82f, 1.0f)});
    }

    if (_replayRecording)
    {
        chips.push_back({"REC", ImVec4(1.0f, 0.42f, 0.42f, 1.0f)});
    }

    if (_replayProgress.active)
    {
        chips.push_back({"REPLAY", ImVec4(0.45f, 0.95f, 0.65f, 1.0f)});
    }

    for (int drive = 0; drive < 2; drive++)
    {
        if (IsModified(drive))
        {
            chips.push_back({std::string("DISK ") + DriveLabel(drive) + " *", ImVec4(1.0f, 0.55f, 0.45f, 1.0f)});
        }
    }

    if (chips.empty())
    {
        return;
    }

    const float spacing = 10.f * _uiScale;
    float totalWidth = 0.f;

    for (const Chip& chip : chips)
    {
        totalWidth += ImGui::CalcTextSize(chip.text.c_str()).x + spacing;
    }

    // Leave the menu names enough room on small windows.
    if (ImGui::GetWindowWidth() - totalWidth < 430.f * _uiScale)
    {
        return;
    }

    float x = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
    const float y = ImGui::GetCursorPosY();

    for (auto it = chips.rbegin(); it != chips.rend(); ++it)
    {
        x -= ImGui::CalcTextSize(it->text.c_str()).x + spacing;
        ImGui::SetCursorPos(ImVec2(x, y));
        ImGui::TextColored(it->color, "%s", it->text.c_str());
    }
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
        _errorMessage = "Unable to save the screenshot to " + target.string();
    }
}

void Gui::Render()
{
    if (_ready)
    {
        ImGui::SFML::Render(*_window);
    }
}

void Gui::ToggleMenu()
{
    _menuVisible = !_menuVisible;

    if (!_menuVisible)
    {
        ShowStatus(std::string("Menu hidden - press ") + Shortcut(HotkeyAction::ToggleMenu) + " to show it again");
    }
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

void Gui::DrawMenu()
{
    if (!_menuVisible || !ImGui::BeginMainMenuBar())
    {
        return;
    }

    if (ImGui::BeginMenu("File"))
    {
        if (ImGui::MenuItem("Save State...", Shortcut(HotkeyAction::SaveState)))
        {
            OpenSaveStateBrowser();
        }

        if (ImGui::MenuItem("Load State...", Shortcut(HotkeyAction::LoadState)))
        {
            OpenLoadStateBrowser();
        }

        ImGui::Separator();

        if (ImGui::MenuItem(
                "Start Replay Recording...",
                Shortcut(HotkeyAction::ToggleReplayRecording),
                false,
                !_replayRecording && static_cast<bool>(_startReplayRecording)
            ))
        {
            ToggleReplayRecording();
        }

        if (ImGui::MenuItem(
                "Stop Replay Recording",
                Shortcut(HotkeyAction::ToggleReplayRecording),
                false,
                _replayRecording && static_cast<bool>(_stopReplayRecording)
            ))
        {
            ToggleReplayRecording();
        }

        ImGui::Separator();

        for (int drive = 0; drive < 2; drive++)
        {
            ImGui::PushID(drive);

            const std::string mountLabel = std::string("Mount Disk ") + DriveLabel(drive) + "...";
            if (ImGui::MenuItem(mountLabel.c_str()))
            {
                GuardUnsaved({drive}, [this, drive] { OpenBrowser(BrowserMode::Mount, drive); });
            }

            const auto floppy = _emulator.GetFloppy(drive);
            const bool mounted = floppy && floppy->IsMounted();

            const std::string ejectLabel = std::string("Eject Disk ") + DriveLabel(drive);
            if (ImGui::MenuItem(ejectLabel.c_str(), nullptr, false, mounted))
            {
                GuardUnsaved({drive}, [this, drive] { EjectDisk(drive); });
            }

            const std::string saveLabel = std::string("Save Disk ") + DriveLabel(drive);
            if (ImGui::MenuItem(saveLabel.c_str(), nullptr, false, mounted))
            {
                SaveDisk(drive);
            }

            const std::string saveAsLabel = std::string("Save Disk ") + DriveLabel(drive) + " As...";
            if (ImGui::MenuItem(saveAsLabel.c_str(), nullptr, false, mounted))
            {
                OpenBrowser(BrowserMode::SaveAs, drive);
            }

            ImGui::PopID();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Save Screenshot", Shortcut(HotkeyAction::Screenshot)))
        {
            SaveScreenshot();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Quit", Shortcut(HotkeyAction::Quit)))
        {
            RequestQuit();
        }

        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Machine"))
    {
        if (ImGui::MenuItem("Reset"))
        {
            _emulator.Reset(false);
        }

        if (ImGui::MenuItem("Hard Reset"))
        {
            _emulator.Reset(true);
        }

        ImGui::Separator();

        bool paused = _emulator.IsPaused();
        if (ImGui::MenuItem("Pause", Shortcut(HotkeyAction::Pause), &paused))
        {
            SetPaused(paused);
        }

        bool regulated = _emulator.IsSpeedRegulated();
        if (ImGui::MenuItem("Real Speed", Shortcut(HotkeyAction::RealSpeed), &regulated))
        {
            SetRealSpeed(regulated);
        }

        ImGui::Separator();

        bool joystick = _settings->GetBool("joystick_enabled");
        if (ImGui::MenuItem("Joystick (mouse)", Shortcut(HotkeyAction::Joystick), &joystick))
        {
            SetJoystickEnabled(joystick);
        }

        ImGui::SameLine();
        HelpMarker("Third-party joystick add-on. Mouse X/Y map to the 0-255 DAC values and the left button is FIRE. Disabled by default; ignored during replay.");

        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Debug"))
    {
        if (ImGui::MenuItem("Record trace", Shortcut(HotkeyAction::TraceRecording), _debugRecording))
        {
            ToggleTraceRecording();
        }

        ImGui::Separator();

        ImGui::MenuItem("CPU", Shortcut(HotkeyAction::CpuDebug), &_showCpuDebug);
        ImGui::MenuItem("Memory", nullptr, &_showMemoryDebug);
        ImGui::MenuItem("Ports", nullptr, &_showPortDebug);
        ImGui::MenuItem("Trace", nullptr, &_showTraceDebug);
        ImGui::MenuItem("TMS5501", nullptr, &_showTms5501Debug);
        ImGui::MenuItem("SMC5027", nullptr, &_showSmc5027Debug);
        ImGui::MenuItem("Replay Status", nullptr, &_showReplayStatus);

        ImGui::Separator();

        if (ImGui::MenuItem("Clear traces", Shortcut(HotkeyAction::ClearTraces)))
        {
            ClearTraces();
        }

        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Sound"))
    {
        bool enabled = _settings->GetBool("sound_enabled");
        if (ImGui::MenuItem("Enable Sound", Shortcut(HotkeyAction::Sound), &enabled))
        {
            SetSoundEnabled(enabled);
        }

        ImGui::Separator();

        int volume = std::clamp(_settings->GetInt("sound_volume"), 0, 100);
        ImGui::SetNextItemWidth(140.f * _uiScale);
        if (ImGui::SliderInt("Volume", &volume, 0, 100, "%d%%"))
        {
            SetSoundVolume(volume);
        }

        ImGui::TextDisabled("SoundWare 1-bit audio");
        ImGui::SameLine();
        HelpMarker("Some disks use the SoundWare add-on. Sound is generated by toggling the serial line, so it only affects programs written for it.");

        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View"))
    {
        const int scale = _settings->GetInt("window_scale");

        for (int option = 1; option <= 4; option++)
        {
            const std::string label = std::to_string(option) + "x";

            if (ImGui::MenuItem(
                    label.c_str(),
                    Shortcut(ScaleHotkey(option)),
                    scale == option && !_settings->GetBool("fullscreen")
                ))
            {
                SetScale(option);
            }
        }

        bool fullscreen = _settings->GetBool("fullscreen");
        if (ImGui::MenuItem("Fullscreen", Shortcut(HotkeyAction::Fullscreen), &fullscreen))
        {
            SetFullscreen(fullscreen);
        }

        bool smooth = _settings->GetBool("smooth_scaling");
        if (ImGui::MenuItem("Smooth Scaling", Shortcut(HotkeyAction::SmoothScaling), &smooth))
        {
            SetSmooth(smooth);
        }

        if (ImGui::MenuItem(
                "CRT Effects",
                Shortcut(HotkeyAction::CrtEffects),
                _settings->GetBool("crt_effects")
            ))
        {
            ToggleCrtEffects();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Disk Panel", Shortcut(HotkeyAction::DiskPanel), _showDiskPanel))
        {
            ToggleDiskPanel();
        }

        if (ImGui::MenuItem(
                "On-screen Keyboard",
                Shortcut(HotkeyAction::OnScreenKeyboard),
                _showKeyboardPanel
            ))
        {
            ToggleOnScreenKeyboard();
        }

        if (ImGui::MenuItem("Hide Menu", Shortcut(HotkeyAction::ToggleMenu)))
        {
            ToggleMenu();
        }

        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Settings"))
    {
        if (ImGui::MenuItem("Preferences...", Shortcut(HotkeyAction::Preferences)))
        {
            ShowPreferences();
        }

        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help"))
    {
        if (ImGui::MenuItem("Keyboard", Shortcut(HotkeyAction::KeyboardHelp)))
        {
            ShowKeyboardHelp();
        }

        if (ImGui::MenuItem("About", Shortcut(HotkeyAction::About)))
        {
            ShowAbout();
        }

        ImGui::EndMenu();
    }

    DrawMenuStatus();

    ImGui::EndMainMenuBar();
}

void Gui::DrawDriveControls(const int drive)
{
    const auto floppy = _emulator.GetFloppy(drive);

    if (!floppy)
    {
        return;
    }

    ImGui::PushID(drive);

    ImGui::Text("Drive %s:", DriveLabel(drive));
    ImGui::SameLine();

    if (floppy->IsMounted())
    {
        const std::string name = fs::path(floppy->GetMountedPath()).filename().string();
        ImGui::Text("%s%s", name.c_str(), floppy->IsModified() ? " *" : "");
    }
    else
    {
        ImGui::TextDisabled("(empty)");
    }

    if (ImGui::Button("Mount..."))
    {
        GuardUnsaved({drive}, [this, drive] { OpenBrowser(BrowserMode::Mount, drive); });
    }

    ImGui::SameLine();

    ImGui::BeginDisabled(!floppy->IsMounted());

    if (ImGui::Button("Eject"))
    {
        GuardUnsaved({drive}, [this, drive] { EjectDisk(drive); });
    }

    ImGui::SameLine();

    if (ImGui::Button("Save"))
    {
        SaveDisk(drive);
    }

    ImGui::EndDisabled();

    ImGui::PopID();
}

void Gui::DrawDiskPanel()
{
    const float menuHeight = ImGui::GetFrameHeight();
    const float width = ImGui::GetIO().DisplaySize.x;

    ImGui::SetNextWindowPos(ImVec2(width - 8.f * _uiScale, menuHeight + 8.f * _uiScale), ImGuiCond_FirstUseEver, ImVec2(1.f, 0.f));

    if (ImGui::Begin("Disks", &_showDiskPanel, ImGuiWindowFlags_AlwaysAutoResize))
    {
        DrawDriveControls(0);
        ImGui::Separator();
        DrawDriveControls(1);
    }

    ImGui::End();
}

void Gui::DrawOnScreenKeyboard()
{
    ImGui::SetNextWindowPos(
        ImVec2(8.f * _uiScale, ImGui::GetFrameHeight() + 8.f * _uiScale),
        ImGuiCond_FirstUseEver,
        ImVec2(0.f, 0.f)
    );

    constexpr ImGuiTableFlags TableFlags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoBordersInBody;

    const auto keyboardModel = ParseOnScreenKeyboardModel(
        _settings->GetString("onscreen_keyboard_model")
    );
    const auto keyboardSize = ParseOnScreenKeyboardSize(
        _settings->GetString("onscreen_keyboard_size")
    );

    int columns = 8;
    float fontScale = 1.f;

    switch (keyboardSize)
    {
        case OnScreenKeyboardSize::Small:
            columns = 10;
            fontScale = 0.85f;
            break;

        case OnScreenKeyboardSize::Medium:
            columns = 8;
            fontScale = 1.f;
            break;

        case OnScreenKeyboardSize::Large:
            columns = 6;
            fontScale = 1.2f;
            break;
    }

    const auto emit = [this](const std::uint32_t source, const CompucolorIIKey key, const bool down) {
        if (_injectVirtualKey)
        {
            _injectVirtualKey(source, key, down);
        }
    };

    std::uint32_t buttonIndex = 0;
    std::size_t rowIndex = 0;

    if (ImGui::Begin(
            "On-screen Keyboard",
            &_showKeyboardPanel,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing
        ))
    {
        ImGui::SetWindowFontScale(fontScale);

        int modelIndex = static_cast<int>(keyboardModel) - 1;
        int sizeIndex = static_cast<int>(keyboardSize);

        ImGui::SetNextItemWidth(110.f * _uiScale);
        if (ImGui::Combo("Model", &modelIndex, "Basic\0Enhanced\0Deluxe\0"))
        {
            SetOnScreenKeyboardModel(static_cast<OnScreenKeyboardModel>(modelIndex + 1));
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.f * _uiScale);
        if (ImGui::Combo("Size", &sizeIndex, "Small\0Medium\0Large\0"))
        {
            SetOnScreenKeyboardSize(static_cast<OnScreenKeyboardSize>(sizeIndex));
        }

        ImGui::TextDisabled("Click a key to tap it. Latched modifiers stay down until clicked again.");
        ImGui::TextDisabled("Clicks are injected as real emulated key events and are captured by replay recording.");

        for (const auto& row : OnScreenKeyRows(keyboardModel))
        {
            ImGui::SeparatorText(row.title);

            const std::string tableId = std::string("##OnScreenKeys") + std::to_string(rowIndex++);

            if (!ImGui::BeginTable(tableId.c_str(), columns, TableFlags))
            {
                continue;
            }

            ImGui::TableNextRow();

            for (const auto& entry : row.keys)
            {
                ImGui::TableSetColumnIndex(static_cast<int>(buttonIndex % columns));

                const bool latched = _latchedVirtualKeys.contains(entry.key);
                const bool isLatch = IsLatchedOnScreenModifier(entry.key);
                std::string label = entry.label;

                if (latched)
                {
                    label += " (on)";
                    ImGui::PushStyleColor(
                        ImGuiCol_Button,
                        ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered)
                    );
                }

                if (ImGui::Button(label.c_str()))
                {
                    if (isLatch)
                    {
                        const std::uint32_t source =
                            LatchSourceBase + static_cast<std::uint32_t>(entry.key);

                        if (latched)
                        {
                            emit(source, entry.key, false);
                            _latchedVirtualKeys.erase(entry.key);
                        }
                        else
                        {
                            emit(source, entry.key, true);
                            _latchedVirtualKeys.insert(entry.key);
                        }
                    }
                    else
                    {
                        const std::uint32_t source = TapSourceBase + buttonIndex;
                        emit(source, entry.key, true);
                        emit(source, entry.key, false);
                    }
                }

                if (latched)
                {
                    ImGui::PopStyleColor();
                }

                ++buttonIndex;

                if (buttonIndex % columns == 0)
                {
                    ImGui::TableNextRow();
                }
            }

            ImGui::EndTable();
        }
    }

    ImGui::End();

    // The close button changes _showKeyboardPanel during Begin().
    if (!_showKeyboardPanel)
    {
        ResetOnScreenKeyboardModifiers();
    }
}

void Gui::DrawSettings()
{
    if (!_showSettings)
    {
        return;
    }

    if (ImGui::Begin("Preferences", &_showSettings, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::SeparatorText("Display");

        bool fullscreen = _settings->GetBool("fullscreen");
        if (ImGui::Checkbox("Fullscreen", &fullscreen))
        {
            SetFullscreen(fullscreen);
        }

        int scale = std::clamp(_settings->GetInt("window_scale"), 1, 8);
        ImGui::SetNextItemWidth(200.f * _uiScale);
        if (ImGui::SliderInt("Window scale", &scale, 1, 8))
        {
            SetScale(scale);
        }

        bool smooth = _settings->GetBool("smooth_scaling");
        if (ImGui::Checkbox("Smooth scaling", &smooth))
        {
            SetSmooth(smooth);
        }

        ImGui::SameLine();
        HelpMarker("Smooths the 384x256 display when it is scaled. Best at non-integer window sizes.");

        int theme = static_cast<int>(ThemeFromInt(_settings->GetInt("theme")));
        ImGui::SetNextItemWidth(200.f * _uiScale);
        if (ImGui::Combo(
            "Theme",
            &theme,
            ThemeNames.data(),
            static_cast<int>(ThemeCount())
        ))
        {
            _settings->SetInt("theme", theme);
            _display->SetTheme(ThemeFromInt(theme));
        }

        bool crt = _settings->GetBool("crt_effects");
        if (ImGui::Checkbox("Enable CRT effects", &crt))
        {
            SetCrtEffects(crt);
        }

        ImGui::SameLine();
        HelpMarker("Scanlines stay locked to the source rows; fuzz rerolls each frame. ImGui and screenshots stay clean.");

        auto drawCrtLayer = [this](const char* label, bool enabled, int intensity,
                                   void (Gui::*setEnabled)(bool),
                                   void (Gui::*setIntensity)(int)) {
            if (ImGui::Checkbox(label, &enabled))
            {
                (this->*setEnabled)(enabled);
            }

            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.f * _uiScale);
            const std::string sliderId = std::string("##") + label + "Intensity";
            if (ImGui::SliderInt(sliderId.c_str(), &intensity, 0, 100, "%d%%"))
            {
                (this->*setIntensity)(intensity);
            }
        };

        bool crtScanlines = _settings->GetBool("crt_scanlines");
        bool crtFuzz = _settings->GetBool("crt_fuzz");
        bool crtVignette = _settings->GetBool("crt_vignette");
        bool crtGlow = _settings->GetBool("crt_glow");

        int crtScanlineIntensity = std::clamp(_settings->GetInt("crt_scanline_intensity"), 0, 100);
        int crtFuzzIntensity = std::clamp(_settings->GetInt("crt_fuzz_intensity"), 0, 100);
        int crtVignetteIntensity = std::clamp(_settings->GetInt("crt_vignette_intensity"), 0, 100);
        int crtGlowIntensity = std::clamp(_settings->GetInt("crt_glow_intensity"), 0, 100);

        ImGui::BeginDisabled(!crt);
        drawCrtLayer("Scanlines", crtScanlines, crtScanlineIntensity, &Gui::SetCrtScanlines, &Gui::SetCrtScanlineIntensity);
        drawCrtLayer("Fuzz", crtFuzz, crtFuzzIntensity, &Gui::SetCrtFuzz, &Gui::SetCrtFuzzIntensity);
        drawCrtLayer("Vignette", crtVignette, crtVignetteIntensity, &Gui::SetCrtVignette, &Gui::SetCrtVignetteIntensity);
        drawCrtLayer("Phosphor glow", crtGlow, crtGlowIntensity, &Gui::SetCrtGlow, &Gui::SetCrtGlowIntensity);
        ImGui::EndDisabled();

        ImGui::SeparatorText("Sound");

        bool enabled = _settings->GetBool("sound_enabled");
        if (ImGui::Checkbox("Enable sound", &enabled))
        {
            SetSoundEnabled(enabled);
        }

        ImGui::SameLine();
        HelpMarker("Sound comes from the optional SoundWare add-on, not the stock machine.");

        int volume = std::clamp(_settings->GetInt("sound_volume"), 0, 100);
        ImGui::BeginDisabled(!enabled);
        ImGui::SetNextItemWidth(200.f * _uiScale);
        if (ImGui::SliderInt("Volume", &volume, 0, 100, "%d%%"))
        {
            SetSoundVolume(volume);
        }
        ImGui::EndDisabled();

        ImGui::TextDisabled("Only SoundWare-aware disks produce audio.");

        ImGui::SeparatorText("Machine");

        int charset = _settings->GetString("charset") == "lowercase" ? 1 : 0;
        const char* charsets[] = {"Standard", "Lowercase"};
        ImGui::SetNextItemWidth(200.f * _uiScale);
        if (ImGui::Combo("Character set", &charset, charsets, 2))
        {
            _settings->SetString("charset", charset == 1 ? "lowercase" : "standard");
            _emulator.SetLowercaseCharset(charset == 1);
        }

        int rom = _settings->GetString("rom_version") == "v6.78" ? 0 : 1;
        const char* roms[] = {"v6.78", "v8.79"};
        ImGui::SetNextItemWidth(200.f * _uiScale);
        if (ImGui::Combo("System ROM", &rom, roms, 2))
        {
            _settings->SetString("rom_version", roms[rom]);
            _emulator.SetRomVersion(rom == 0 ? Compucolor::RomVersion::V6_78 : Compucolor::RomVersion::V8_79);
        }

        ImGui::TextDisabled("Changing the ROM performs a hard reset.");

        bool regulated = _emulator.IsSpeedRegulated();
        if (ImGui::Checkbox("Run at real speed", &regulated))
        {
            _emulator.SetSpeedRegulated(regulated);
            _settings->SetBool("speed_regulated", regulated);
        }

        ImGui::SameLine();
        HelpMarker("Turn off to run the CPU as fast as possible.");

        bool joystick = _settings->GetBool("joystick_enabled");
        if (ImGui::Checkbox("Enable joystick (mouse)", &joystick))
        {
            SetJoystickEnabled(joystick);
        }

        ImGui::SameLine();
        HelpMarker("Mouse X/Y map to the joystick DACs: left edge 0, right edge 255, top 255, bottom 0. The left mouse button is FIRE. Live input is ignored while replay is active.");
    }

    ImGui::End();
}

void Gui::DrawKeyHelp()
{
    if (!_showKeys)
    {
        return;
    }

    if (ImGui::Begin("Keyboard", &_showKeys, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::SeparatorText("Host shortcuts");
        ImGui::TextDisabled("Alt is reserved for these host shortcuts and is not sent to the Compucolor.");
        ImGui::BulletText("%s: fullscreen", Shortcut(HotkeyAction::Fullscreen));
        ImGui::BulletText(
            "%s .. %s: window scale",
            Shortcut(ScaleHotkey(1)),
            Shortcut(ScaleHotkey(4))
        );
        ImGui::BulletText("%s: smooth scaling", Shortcut(HotkeyAction::SmoothScaling));
        ImGui::BulletText("%s: toggle CRT effects", Shortcut(HotkeyAction::CrtEffects));
        ImGui::BulletText("%s: sound on / off", Shortcut(HotkeyAction::Sound));
        ImGui::BulletText("%s: show or hide the menu", Shortcut(HotkeyAction::ToggleMenu));
        ImGui::BulletText("%s: save a screenshot", Shortcut(HotkeyAction::Screenshot));
        ImGui::BulletText(
            "%s / %s: save / load state",
            Shortcut(HotkeyAction::SaveState),
            Shortcut(HotkeyAction::LoadState)
        );
        ImGui::BulletText("%s: start or stop replay recording", Shortcut(HotkeyAction::ToggleReplayRecording));
        ImGui::BulletText("%s: pause or resume", Shortcut(HotkeyAction::Pause));
        ImGui::BulletText("%s: toggle real speed", Shortcut(HotkeyAction::RealSpeed));
        ImGui::BulletText("%s: show or hide the disk panel", Shortcut(HotkeyAction::DiskPanel));
        ImGui::BulletText("%s: show or hide the on-screen keyboard", Shortcut(HotkeyAction::OnScreenKeyboard));
        ImGui::BulletText("%s: enable or disable joystick emulation", Shortcut(HotkeyAction::Joystick));
        ImGui::BulletText("%s: start or stop trace recording", Shortcut(HotkeyAction::TraceRecording));
        ImGui::BulletText("%s: clear traces", Shortcut(HotkeyAction::ClearTraces));
        ImGui::BulletText("%s: toggle the CPU debug window", Shortcut(HotkeyAction::CpuDebug));
        ImGui::BulletText("%s: preferences", Shortcut(HotkeyAction::Preferences));
        ImGui::BulletText("%s: keyboard help", Shortcut(HotkeyAction::KeyboardHelp));
        ImGui::BulletText("%s: about", Shortcut(HotkeyAction::About));
        ImGui::BulletText("%s: quit", Shortcut(HotkeyAction::Quit));

        ImGui::SeparatorText("PC keys on the Compucolor");
        ImGui::BulletText("On-screen keyboard: mouse-driven access to every CC2 key, including unmapped ones");
        ImGui::BulletText("Joystick: enable with %s; mouse X/Y and the left button drive the optional add-on", Shortcut(HotkeyAction::Joystick));
        ImGui::BulletText("Right Windows key: REPEAT; left Windows key: AUTO");
        ImGui::BulletText("Ctrl: CONTROL");
        ImGui::BulletText("Symbols follow the printed character, e.g. Shift+; is ':' and Shift+7 is '&'");
        ImGui::BulletText("Arrow keys, Home, Tab: cursor keys");
        ImGui::BulletText("Insert / Delete: insert and delete character");
        ImGui::BulletText("Page Up / Page Down: erase page / erase line");
        ImGui::BulletText("Pause: BREAK; End: HOME");
        ImGui::BulletText("Backspace: left arrow / delete");
        ImGui::BulletText("Enter: RETURN");
        ImGui::BulletText("F1 .. F15: function keys");
    }

    ImGui::End();
}

void Gui::DrawAbout()
{
    if (!_showAbout)
    {
        return;
    }

    if (ImGui::Begin("About", &_showAbout, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Compucolor II Emulator");
        ImGui::TextDisabled("An 8080-based home computer, emulated in C++.");

        ImGui::Separator();

        ImGui::BulletText("Intel 8080 CPU with cycle-paced timing");
        ImGui::BulletText("CRT controller with scroll, blink and plot characters");
        ImGui::BulletText("Two floppy drives with .ccvf disk images");
        ImGui::BulletText("Optional SoundWare add-on audio");
        ImGui::BulletText("Optional third-party joystick add-on controlled by the mouse");

        ImGui::SeparatorText("Credits and references");
        // TextWrapped wraps to the current window width, which is unstable with
        // AlwaysAutoResize; use an explicit wrap position for readable URLs.
        const float creditsWrapPos = ImGui::GetCursorPosX() + ImGui::GetFontSize() * 64.0f;
        ImGui::PushTextWrapPos(creditsWrapPos);
        ImGui::TextUnformatted("Reference point: https://github.com/jtbattle/ccemu");
        ImGui::TextUnformatted("Documentation and community resources: https://www.compucolor.org");
        ImGui::TextUnformatted("Intel 8080 CPU emulation core used by this project, wrapped by local code: https://github.com/superzazu/8080");
        ImGui::TextUnformatted("UI libraries: https://github.com/ocornut/imgui and https://github.com/eliasdaler/imgui-sfml");

        ImGui::SeparatorText("License");
        ImGui::TextUnformatted("This project is MIT licensed (Copyright 2021 Nathan Mentley). See LICENSE.md for details. Third-party components retain their own licenses.");
        ImGui::PopTextWrapPos();

        ImGui::Separator();

        ImGui::TextDisabled("Press %s to show or hide the menu.", Shortcut(HotkeyAction::ToggleMenu));
    }

    ImGui::End();
}

void Gui::DrawDebugWindows()
{
    if (_debug)
    {
        // UI-only ring buffers are expensive at instruction frequency. Only
        // fill them while the windows that read them are visible.
        _debug->SetCaptureEnabled(_showTraceDebug || _showPortDebug);
    }

    DrawCpuDebug();
    DrawMemoryDebug();
    DrawPortDebug();
    DrawTraceDebug();
    DrawTms5501Debug();
    DrawSmc5027Debug();
    DrawReplayStatus();
}

void Gui::DrawCpuDebug()
{
    if (!_showCpuDebug || !_debug)
    {
        return;
    }

    if (ImGui::Begin("CPU - Debug", &_showCpuDebug, ImGuiWindowFlags_AlwaysAutoResize))
    {
        const auto cpu = _debug->GetCpuState();

        ImGui::SeparatorText("State");
        ImGui::Text(
            "PC %04X    SP %04X    CYC %llu",
            cpu.pc,
            cpu.sp,
            static_cast<unsigned long long>(cpu.cycles)
        );
        ImGui::Text(
            "Emulated time %llu us",
            static_cast<unsigned long long>(cpu.emulatedNanoseconds / 1000)
        );
        ImGui::Text(
            "Interrupt %s    RST %02X    IFF %s",
            cpu.interruptPending ? "pending" : "none",
            static_cast<unsigned int>(cpu.interruptVector),
            cpu.iff ? "set" : "clear"
        );

        ImGui::SeparatorText("Registers");
        ImGui::Text(
            "A %02X   B %02X   C %02X   D %02X",
            static_cast<unsigned int>(cpu.a),
            static_cast<unsigned int>(cpu.b),
            static_cast<unsigned int>(cpu.c),
            static_cast<unsigned int>(cpu.d)
        );
        ImGui::Text(
            "E %02X   H %02X   L %02X   HL %04X",
            static_cast<unsigned int>(cpu.e),
            static_cast<unsigned int>(cpu.h),
            static_cast<unsigned int>(cpu.l),
            static_cast<unsigned int>(cpu.h) << 8 | static_cast<unsigned int>(cpu.l)
        );

        ImGui::SeparatorText("Flags");
        struct Flag {
            const char* name;
            bool value;
        };

        const Flag flags[] = {
            {"S", cpu.sf}, {"Z", cpu.zf}, {"H", cpu.hf}, {"P", cpu.pf},
            {"C", cpu.cf}, {"I", cpu.iff}, {"HALT", cpu.halted}
        };

        for (std::size_t i = 0; i < std::size(flags); i++)
        {
            if (i != 0)
            {
                ImGui::SameLine();
            }

            ImGui::TextColored(
                flags[i].value
                    ? ImVec4(0.98f, 0.80f, 0.44f, 1.f)
                    : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
                "%s",
                flags[i].name
            );
        }

        ImGui::SeparatorText("Next instruction");
        std::array<uint8_t, 3> bytes = {
            _debug->ReadMemory(cpu.pc),
            _debug->ReadMemory(static_cast<uint16_t>(cpu.pc + 1)),
            _debug->ReadMemory(static_cast<uint16_t>(cpu.pc + 2))
        };

        const auto instruction = Disassemble8080(bytes.data(), cpu.pc);

        ImGui::Text("%04X: %s", cpu.pc, instruction.text.c_str());
        ImGui::TextDisabled(
            "Bytes: %02X %02X %02X",
            static_cast<unsigned int>(bytes[0]),
            static_cast<unsigned int>(bytes[1]),
            static_cast<unsigned int>(bytes[2])
        );

        ImGui::SeparatorText("Control");
        const bool paused = _emulator.IsPaused();

        if (ImGui::Button(paused ? "Resume" : "Pause"))
        {
            if (paused)
            {
                _emulator.Resume();
            }
            else
            {
                _emulator.Pause();
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Reset"))
        {
            _emulator.Reset(false);
        }

        ImGui::SameLine();
        if (ImGui::Button("Hard Reset"))
        {
            _emulator.Reset(true);
        }

        ImGui::TextDisabled("Pause the machine before editing memory.");
    }

    ImGui::End();
}

void Gui::DrawMemoryDebug()
{
    if (!_showMemoryDebug || !_debug)
    {
        return;
    }

    ImGui::SetNextWindowSize(
        ImVec2(520.f * _uiScale, 340.f * _uiScale),
        ImGuiCond_FirstUseEver
    );

    if (ImGui::Begin("Memory - Debug", &_showMemoryDebug))
    {
        ImGui::SetNextItemWidth(90.f * _uiScale);

        bool gotoAddress = ImGui::InputText(
            "Address",
            _memoryAddressText,
            sizeof(_memoryAddressText),
            ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue
        );

        ImGui::SameLine();
        gotoAddress = ImGui::Button("Goto") || gotoAddress;

        if (gotoAddress)
        {
            uint16_t parsed = 0;
            if (ParseHexAddress(_memoryAddressText, parsed))
            {
                _memoryViewAddress = static_cast<uint16_t>(parsed & 0xFFC0);
                std::snprintf(
                    _memoryAddressText,
                    sizeof(_memoryAddressText),
                    "%04X",
                    _memoryViewAddress
                );
            }
            else
            {
                ShowStatus("Enter a hexadecimal address (0000-FFFF)");
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("-64"))
        {
            _memoryViewAddress = static_cast<uint16_t>(_memoryViewAddress - 64);
        }

        ImGui::SameLine();
        if (ImGui::Button("+64"))
        {
            _memoryViewAddress = static_cast<uint16_t>(_memoryViewAddress + 64);
        }

        ImGui::TextDisabled(
            "Region: %s%s",
            MemoryRegion(_memoryViewAddress),
            _emulator.IsPaused() ? "" : "  -  running (edits disabled)"
        );

        ImGui::BeginDisabled(!_emulator.IsPaused());

        if (ImGui::BeginTable(
            "debug-memory",
            10,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_ScrollY | ImGuiTableFlags_Hideable
        ))
        {
            ImGui::TableSetupColumn("Addr", ImGuiTableColumnFlags_WidthFixed, 48.f * _uiScale);

            for (int column = 0; column < 8; column++)
            {
                char label[8];
                std::snprintf(label, sizeof(label), "%X", column);
                ImGui::TableSetupColumn(label, ImGuiTableColumnFlags_WidthFixed, 32.f * _uiScale);
            }

            ImGui::TableSetupColumn("ASCII", ImGuiTableColumnFlags_WidthFixed, 110.f * _uiScale);
            ImGui::TableHeadersRow();

            constexpr int RowCount = 8;

            for (int row = 0; row < RowCount; row++)
            {
                const uint16_t rowAddress = static_cast<uint16_t>(
                    _memoryViewAddress + row * 8
                );

                std::array<char, 9> ascii{};
                ascii[8] = '\0';

                ImGui::TableNextRow();

                ImGui::TableNextColumn();
                ImGui::Text("%04X", rowAddress);

                for (int column = 0; column < 8; column++)
                {
                    const uint16_t address = static_cast<uint16_t>(rowAddress + column);
                    uint8_t byte = _debug->ReadMemory(address);

                    ImGui::TableNextColumn();
                    ImGui::PushID(static_cast<int>(address));

                    // Tighter padding lets both hex digits fit without widening
                    // the table or the window.
                    ImGui::PushStyleVar(
                        ImGuiStyleVar_FramePadding,
                        ImVec2(2.f * _uiScale, 2.f * _uiScale)
                    );
                    ImGui::SetNextItemWidth(-1.f);

                    if (ImGui::InputScalar(
                        "##byte",
                        ImGuiDataType_U8,
                        &byte,
                        nullptr,
                        nullptr,
                        "%02X",
                        ImGuiInputTextFlags_CharsHexadecimal
                    ))
                    {
                        _debug->WriteMemory(address, byte);
                    }

                    ImGui::PopStyleVar();
                    ImGui::PopID();

                    ascii[static_cast<std::size_t>(column)] =
                        byte >= 0x20 && byte <= 0x7E
                            ? static_cast<char>(byte)
                            : '.';
                }

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(ascii.data());
            }

            ImGui::EndTable();
        }

        ImGui::EndDisabled();
    }

    ImGui::End();
}

void Gui::DrawPortDebug()
{
    if (!_showPortDebug || !_debug)
    {
        return;
    }

    ImGui::SetNextWindowSize(
        ImVec2(660.f * _uiScale, 420.f * _uiScale),
        ImGuiCond_FirstUseEver
    );

    if (ImGui::Begin("Ports - Debug", &_showPortDebug))
    {
        if (ImGui::Checkbox("Record trace", &_debugRecording))
        {
            if (_debugHub)
            {
                _debugHub->SetEnabled(_debugRecording);
            }

            if (_debug)
            {
                _debug->SetEnabled(_debugRecording);
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Clear"))
        {
            _debug->Clear();
        }

        if (ImGui::CollapsingHeader("Filters"))
        {
            ImGui::Checkbox("Enabled", &_portFilter.enabled);
            ImGui::SameLine();
            ImGui::Checkbox("Stop on match", &_portFilter.stopOnMatch);

            ImGui::Checkbox("Port range", &_portFilter.filterByPort);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(60.f * _uiScale);
            ImGui::InputScalar(
                "From##port-from",
                ImGuiDataType_U8,
                &_portFilter.portFrom,
                nullptr,
                nullptr,
                "%02X",
                ImGuiInputTextFlags_CharsHexadecimal
            );
            ImGui::SameLine();
            ImGui::SetNextItemWidth(60.f * _uiScale);
            ImGui::InputScalar(
                "To##port-to",
                ImGuiDataType_U8,
                &_portFilter.portTo,
                nullptr,
                nullptr,
                "%02X",
                ImGuiInputTextFlags_CharsHexadecimal
            );

            int direction = static_cast<int>(_portFilter.direction);
            ImGui::RadioButton("Any##port-direction", &direction, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Read##port-direction", &direction, 1);
            ImGui::SameLine();
            ImGui::RadioButton("Write##port-direction", &direction, 2);
            _portFilter.direction = static_cast<DebugPortDirection>(direction);

            if (ImGui::Button("Rearm##ports"))
            {
                _debug->RearmTriggers();
            }

            ImGui::SameLine();
            ImGui::Text(
                "Triggered: %s",
                _debug->IsPortTriggered() ? "yes" : "no"
            );
        }

        _debug->SetPortFilter(_portFilter);

        ImGui::TextDisabled(
            "Live joystick: %s  X %02X (%3u)  Y %02X (%3u)  FIRE %s",
            _settings->GetBool("joystick_enabled") ? "enabled" : "disabled",
            static_cast<unsigned int>(_joystickReadoutX),
            static_cast<unsigned int>(_joystickReadoutX),
            static_cast<unsigned int>(_joystickReadoutY),
            static_cast<unsigned int>(_joystickReadoutY),
            _joystickReadoutFire ? "pressed" : "released"
        );

        ImGui::TextDisabled("Newest first - %d entries buffered", 512);

        if (ImGui::BeginTable(
            "debug-ports",
            7,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX
        ))
        {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 60.f * _uiScale);
            ImGui::TableSetupColumn("PC", ImGuiTableColumnFlags_WidthFixed, 60.f * _uiScale);
            ImGui::TableSetupColumn("R/W", ImGuiTableColumnFlags_WidthFixed, 45.f * _uiScale);
            ImGui::TableSetupColumn("Port", ImGuiTableColumnFlags_WidthFixed, 55.f * _uiScale);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, 65.f * _uiScale);
            ImGui::TableSetupColumn("Bits", ImGuiTableColumnFlags_WidthFixed, 95.f * _uiScale);
            ImGui::TableSetupColumn("Device");
            ImGui::TableHeadersRow();

            const auto ports = _debug->GetPorts();

            for (auto it = ports.rbegin(); it != ports.rend(); ++it)
            {
                ImGui::TableNextRow();

                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(it->sequence));

                ImGui::TableNextColumn();
                ImGui::Text("%04X", it->pc);

                ImGui::TableNextColumn();
                ImGui::TextColored(
                    it->isWrite
                        ? ImVec4(0.98f, 0.80f, 0.44f, 1.f)
                        : ImVec4(0.47f, 0.79f, 0.69f, 1.f),
                    "%s",
                    it->isWrite ? "OUT" : "IN"
                );

                ImGui::TableNextColumn();
                ImGui::Text("%02X", static_cast<unsigned int>(it->port));

                ImGui::TableNextColumn();
                ImGui::Text("%02X", static_cast<unsigned int>(it->value));

                ImGui::TableNextColumn();
                const std::string bits = ByteBits(it->value);
                ImGui::TextUnformatted(bits.c_str());

                ImGui::TableNextColumn();
                ImGui::Text("%s", PortDevice(it->port));
            }

            ImGui::EndTable();
        }
    }

    ImGui::End();
}

void Gui::DrawTraceDebug()
{
    if (!_showTraceDebug || !_debug)
    {
        return;
    }

    ImGui::SetNextWindowSize(
        ImVec2(760.f * _uiScale, 460.f * _uiScale),
        ImGuiCond_FirstUseEver
    );

    if (ImGui::Begin("Trace - Debug", &_showTraceDebug))
    {
        if (ImGui::Checkbox("Record trace", &_debugRecording))
        {
            if (_debugHub)
            {
                _debugHub->SetEnabled(_debugRecording);
            }

            if (_debug)
            {
                _debug->SetEnabled(_debugRecording);
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Clear"))
        {
            _debug->Clear();
        }

        if (ImGui::CollapsingHeader("Filters"))
        {
            ImGui::Checkbox("Enabled", &_instructionFilter.enabled);
            ImGui::SameLine();
            ImGui::Checkbox("Stop on match", &_instructionFilter.stopOnMatch);

            ImGui::Checkbox("PC range", &_instructionFilter.filterByPc);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(70.f * _uiScale);
            ImGui::InputScalar(
                "From##pc-from",
                ImGuiDataType_U16,
                &_instructionFilter.pcFrom,
                nullptr,
                nullptr,
                "%04X",
                ImGuiInputTextFlags_CharsHexadecimal
            );
            ImGui::SameLine();
            ImGui::SetNextItemWidth(70.f * _uiScale);
            ImGui::InputScalar(
                "To##pc-to",
                ImGuiDataType_U16,
                &_instructionFilter.pcTo,
                nullptr,
                nullptr,
                "%04X",
                ImGuiInputTextFlags_CharsHexadecimal
            );

            ImGui::SetNextItemWidth(220.f * _uiScale);
            ImGui::InputText(
                "Mnemonic contains",
                _instructionFilterText,
                sizeof(_instructionFilterText),
                ImGuiInputTextFlags_CharsUppercase
            );
            _instructionFilter.text = _instructionFilterText;

            if (ImGui::Button("Rearm##trace"))
            {
                _debug->RearmTriggers();
            }

            ImGui::SameLine();
            ImGui::Text(
                "Triggered: %s",
                _debug->IsInstructionTriggered() ? "yes" : "no"
            );
        }

        _debug->SetInstructionFilter(_instructionFilter);

        ImGui::TextDisabled("Newest first - shows the last 512 instructions");

        if (ImGui::BeginTable(
            "debug-trace",
            6,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX
        ))
        {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 60.f * _uiScale);
            ImGui::TableSetupColumn("PC", ImGuiTableColumnFlags_WidthFixed, 60.f * _uiScale);
            ImGui::TableSetupColumn("Bytes", ImGuiTableColumnFlags_WidthFixed, 95.f * _uiScale);
            ImGui::TableSetupColumn("Instruction");
            ImGui::TableSetupColumn("Cycles", ImGuiTableColumnFlags_WidthFixed, 60.f * _uiScale);
            ImGui::TableSetupColumn("Flags", ImGuiTableColumnFlags_WidthFixed, 95.f * _uiScale);
            ImGui::TableHeadersRow();

            const auto instructions = _debug->GetInstructions();

            for (auto it = instructions.rbegin(); it != instructions.rend(); ++it)
            {
                const auto instruction = Disassemble8080(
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

                ImGui::TableNextRow();

                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(it->sequence));

                ImGui::TableNextColumn();
                ImGui::Text("%04X", it->before.pc);

                ImGui::TableNextColumn();
                ImGui::Text(
                    "%02X %02X %02X",
                    static_cast<unsigned int>(it->bytes[0]),
                    static_cast<unsigned int>(it->bytes[1]),
                    static_cast<unsigned int>(it->bytes[2])
                );

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(instruction.text.c_str());

                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(it->cycles));

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(flags.c_str());
            }

            ImGui::EndTable();
        }
    }

    ImGui::End();
}

void Gui::DrawTms5501Debug()
{
    if (!_showTms5501Debug || !_debug)
    {
        return;
    }

    if (ImGui::Begin(
        "TMS5501 - Debug",
        &_showTms5501Debug,
        ImGuiWindowFlags_AlwaysAutoResize
    ))
    {
        const auto state = _debug->GetTms5501State();
        const std::string statusBits = ByteBits(state.status);
        const std::string maskBits = ByteBits(state.intMask);
        const std::string pendingBits = ByteBits(state.intStatus);
        const std::string outportBits = ByteBits(state.outport);

        ImGui::SeparatorText("Status");
        ImGui::Text("SSTATUS %02X  %s", static_cast<unsigned int>(state.status), statusBits.c_str());
        ImGui::TextDisabled("FE OVR RCV RBL XBE INT FBD SBD (bit 7 first)");

        ImGui::SeparatorText("Interrupts");
        ImGui::Text("Mask    %02X  %s", static_cast<unsigned int>(state.intMask), maskBits.c_str());
        ImGui::Text("Pending %02X  %s", static_cast<unsigned int>(state.intStatus), pendingBits.c_str());
        ImGui::Text("RST vector: %02X", static_cast<unsigned int>(state.pendingInterrupt));
        ImGui::TextDisabled("INT7..INT0: timer5, timer4, TX, RX, timer3, sensor, timer2, timer1");

        ImGui::SeparatorText("Timers");
        ImGui::Text(
            "1 %02X   2 %02X   3 %02X   4 %02X   5 %02X",
            static_cast<unsigned int>(state.timers[0]),
            static_cast<unsigned int>(state.timers[1]),
            static_cast<unsigned int>(state.timers[2]),
            static_cast<unsigned int>(state.timers[3]),
            static_cast<unsigned int>(state.timers[4])
        );

        ImGui::SeparatorText("Serial and I/O");
        ImGui::Text(
            "Rate %02X   DSC %02X   RX %02X   TX %02X   depth %u",
            static_cast<unsigned int>(state.rate),
            static_cast<unsigned int>(state.dscCmd),
            static_cast<unsigned int>(state.rxData),
            static_cast<unsigned int>(state.txData),
            static_cast<unsigned int>(state.txDataCount)
        );
        ImGui::Text(
            "Serial %s   Audio TXD %s",
            state.serialSelected ? "selected" : "idle",
            state.audioLevel ? "high" : "low"
        );
        ImGui::Text("Outport %02X  %s", static_cast<unsigned int>(state.outport), outportBits.c_str());
        ImGui::TextDisabled(
            "FDD1 %s   FDD2 %s",
            state.floppy1Selected ? "selected" : "idle",
            state.floppy2Selected ? "selected" : "idle"
        );
    }

    ImGui::End();
}

void Gui::DrawSmc5027Debug()
{
    if (!_showSmc5027Debug || !_debug)
    {
        return;
    }

    if (ImGui::Begin(
        "SMC5027 - Debug",
        &_showSmc5027Debug,
        ImGuiWindowFlags_AlwaysAutoResize
    ))
    {
        const auto state = _debug->GetSmc5027State();

        ImGui::SeparatorText("Registers");
        ImGui::Text(
            "Cursor X %u   Cursor Y %u",
            static_cast<unsigned int>(state.cursorX),
            static_cast<unsigned int>(state.cursorY)
        );
        ImGui::Text(
            "First display row %u of 32",
            static_cast<unsigned int>(state.firstDisplayRow)
        );

        ImGui::SeparatorText("Viewport");
        for (int row = 0; row < 32; row++)
        {
            if (row != 0 && row % 16 == 0)
            {
                ImGui::NewLine();
            }

            const bool visible = row == state.firstDisplayRow;
            ImGui::TextColored(
                visible
                    ? ImVec4(0.98f, 0.80f, 0.44f, 1.f)
                    : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
                "%02X ",
                row
            );
            ImGui::SameLine();
        }

        ImGui::NewLine();
        ImGui::TextDisabled("Highlighted row is the current scroll origin.");
    }

    ImGui::End();
}

void Gui::DrawReplayStatus()
{
    const bool active = _replayRecording || _replayProgress.active;

    if (!_showReplayStatus && !active)
    {
        return;
    }

    const auto formatTime = [](const uint64_t nanoseconds) {
        if (nanoseconds == std::numeric_limits<uint64_t>::max())
        {
            return std::string("none");
        }

        std::ostringstream out;
        out << (nanoseconds / 1000) << " us";
        return out.str();
    };

    if (ImGui::Begin("Replay Status", &_showReplayStatus, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Recording  %s", _replayRecording ? "active" : "off");
        ImGui::Text("Replay     %s", _replayProgress.active ? "active" : "idle");

        ImGui::Separator();

        ImGui::Text(
            "Now        %s",
            formatTime(_replayProgress.currentNanoseconds).c_str()
        );
        ImGui::Text(
            "Next input %s",
            formatTime(_replayProgress.nextEventNanoseconds).c_str()
        );
        ImGui::Text(
            "Stop       %s",
            _replayProgress.active
                ? formatTime(_replayProgress.stopNanoseconds).c_str()
                : "n/a"
        );
        ImGui::Text(
            "Input      %llu / %llu",
            static_cast<unsigned long long>(_replayProgress.appliedEvents),
            static_cast<unsigned long long>(_replayProgress.totalEvents)
        );

        ImGui::Separator();
        ImGui::TextDisabled("Times are in emulated machine time, not wall clock time.");
        ImGui::TextDisabled("Live keyboard input is ignored during replay.");
    }

    ImGui::End();
}

const char* Gui::MemoryRegion(const uint16_t address)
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

const char* Gui::PortDevice(const uint8_t port)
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

std::string Gui::ByteBits(const uint8_t value)
{
    std::string bits(8, '0');

    for (std::size_t i = 0; i < bits.size(); i++)
    {
        bits[7 - i] = (value & (1U << i)) ? '1' : '0';
    }

    return bits;
}

bool Gui::ParseHexAddress(const char* text, uint16_t& address)
{
    if (!text || *text == '\0')
    {
        return false;
    }

    uint32_t value = 0;

    for (const char* cursor = text; *cursor != '\0'; ++cursor)
    {
        uint32_t digit = 0;

        if (*cursor >= '0' && *cursor <= '9')
        {
            digit = static_cast<uint32_t>(*cursor - '0');
        }
        else if (*cursor >= 'a' && *cursor <= 'f')
        {
            digit = static_cast<uint32_t>(*cursor - 'a') + 10;
        }
        else if (*cursor >= 'A' && *cursor <= 'F')
        {
            digit = static_cast<uint32_t>(*cursor - 'A') + 10;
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

    address = static_cast<uint16_t>(value);
    return true;
}

void Gui::OpenBrowser(const BrowserMode mode, const int drive)
{
    _browserMode = mode;
    _browserDrive = drive;

    const bool stateBrowser = mode == BrowserMode::SaveState || mode == BrowserMode::LoadState;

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

    _browserDir = fs::absolute(start, error);

    std::memset(_fileName, 0, sizeof(_fileName));

    if (mode == BrowserMode::SaveAs)
    {
        const auto floppy = _emulator.GetFloppy(drive);
        const std::string name = floppy ? fs::path(floppy->GetMountedPath()).filename().string() : std::string();
        std::strncpy(_fileName, name.c_str(), sizeof(_fileName) - 1);
    }
    else if (mode == BrowserMode::SaveReplay)
    {
        std::strncpy(_fileName, "replay.cc2replay.json", sizeof(_fileName) - 1);
    }
    else if (stateBrowser)
    {
        const std::string name = fs::path(_settings->GetString("state_path")).filename().string();
        std::strncpy(_fileName, name.c_str(), sizeof(_fileName) - 1);
    }

    _openBrowser = true;
}

void Gui::DrawBrowser()
{
    bool open = true;

    ImGui::SetNextWindowSize(ImVec2(420.f * _uiScale, 320.f * _uiScale), ImGuiCond_Appearing);

    if (!ImGui::BeginPopupModal(BrowserPopup, &open))
    {
        return;
    }

    const bool stateBrowser = _browserMode == BrowserMode::SaveState
        || _browserMode == BrowserMode::LoadState;
    const bool savingDisk = _browserMode == BrowserMode::SaveAs;
    const char* extension = _browserMode == BrowserMode::SaveReplay
        ? ReplayExtension
        : stateBrowser
            ? StateExtension
            : DiskExtension;
    const char* actionLabel = _browserMode == BrowserMode::LoadState ? "Load" : "Save";
    if (_browserMode == BrowserMode::Mount)
    {
        actionLabel = "Mount";
    }

    if (_browserMode == BrowserMode::SaveReplay)
    {
        ImGui::TextUnformatted("Save replay bundle to");
    }
    else if (_browserMode == BrowserMode::SaveState)
    {
        ImGui::TextUnformatted("Save emulator state to");
    }
    else if (_browserMode == BrowserMode::LoadState)
    {
        ImGui::TextUnformatted("Load emulator state from");
    }
    else
    {
        ImGui::Text(
            "%s Drive %s",
            savingDisk ? "Save disk from" : "Mount into",
            DriveLabel(_browserDrive)
        );
    }

    ImGui::TextWrapped("%s", _browserDir.string().c_str());

    if (ImGui::Button("Up") && _browserDir.has_parent_path())
    {
        _browserDir = _browserDir.parent_path();
    }

    std::vector<fs::path> directories;
    std::vector<fs::path> files;

    std::error_code error;
    for (fs::directory_iterator it(_browserDir, fs::directory_options::skip_permission_denied, error), end;
         !error && it != end;
         it.increment(error))
    {
        std::error_code entryError;

        if (it->is_directory(entryError))
        {
            directories.push_back(it->path());
        }
        else if (it->path().extension() == extension)
        {
            files.push_back(it->path());
        }
    }

    std::sort(directories.begin(), directories.end());
    std::sort(files.begin(), files.end());

    bool accepted = false;

    ImGui::BeginChild("entries", ImVec2(0.f, -ImGui::GetFrameHeightWithSpacing() * 2.f), ImGuiChildFlags_Borders);

    fs::path enter;

    for (const fs::path& directory : directories)
    {
        const std::string label = "[dir] " + directory.filename().string();

        if (ImGui::Selectable(label.c_str()))
        {
            enter = directory;
        }
    }

    for (const fs::path& file : files)
    {
        const std::string name = file.filename().string();

        if (ImGui::Selectable(name.c_str(), name == _fileName, ImGuiSelectableFlags_AllowDoubleClick))
        {
            std::memset(_fileName, 0, sizeof(_fileName));
            std::strncpy(_fileName, name.c_str(), sizeof(_fileName) - 1);

            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                accepted = true;
            }
        }
    }

    ImGui::EndChild();

    if (!enter.empty())
    {
        _browserDir = enter;
    }

    ImGui::InputText("File name", _fileName, sizeof(_fileName), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("Double-click a file or press Enter to continue.");

    ImGui::BeginDisabled(_fileName[0] == '\0');
    if (ImGui::Button(actionLabel))
    {
        accepted = true;
    }
    ImGui::EndDisabled();

    ImGui::SameLine();

    if (ImGui::Button("Cancel"))
    {
        open = false;
    }

    if (accepted && _fileName[0] != '\0')
    {
        AcceptBrowser();
        open = false;
    }

    if (!open)
    {
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

void Gui::AcceptBrowser()
{
    fs::path target = _browserDir / _fileName;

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

        _settings->SetString("last_disk_dir", _browserDir.string());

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

        _settings->SetString("last_disk_dir", _browserDir.string());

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
            _settings->SetString("last_disk_dir", _browserDir.string());
            ShowStatus("Saved disk " + target.filename().string());
        }
        else
        {
            _errorMessage = saveError;
        }

        return;
    }

    if (MountDisk(_browserDrive, target.string()))
    {
        ShowStatus("Mounted " + target.filename().string() + " in drive " + DriveLabel(_browserDrive));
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

    _pendingDrives = std::move(modified);
    _pendingAction = std::move(action);
    _openUnsaved = true;
}

bool Gui::IsModified(const int drive) const
{
    const auto floppy = _emulator.GetFloppy(drive);

    return floppy && floppy->IsMounted() && floppy->IsModified();
}

void Gui::DrawUnsavedPrompt()
{
    if (!ImGui::BeginPopupModal(UnsavedPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        return;
    }

    for (const int drive : _pendingDrives)
    {
        ImGui::Text("Disk %s has unsaved changes.", DriveLabel(drive));
    }

    std::function<void()> run;

    if (ImGui::Button("Save and continue"))
    {
        bool allSaved = true;

        for (const int drive : _pendingDrives)
        {
            const auto floppy = _emulator.GetFloppy(drive);
            std::string saveError;

            if (floppy && !floppy->Save(saveError))
            {
                _errorMessage = saveError;
                allSaved = false;
            }
        }

        if (allSaved)
        {
            run = std::move(_pendingAction);
        }

        ImGui::CloseCurrentPopup();
    }

    ImGui::SameLine();

    if (ImGui::Button("Discard"))
    {
        run = std::move(_pendingAction);
        ImGui::CloseCurrentPopup();
    }

    ImGui::SameLine();

    if (ImGui::Button("Cancel"))
    {
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();

    // Run after the popup so actions that open other popups do not nest inside this one.
    if (run)
    {
        _pendingAction = nullptr;
        _pendingDrives.clear();
        run();
    }
}

void Gui::DrawError()
{
    if (!ImGui::BeginPopupModal(ErrorPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        return;
    }

    ImGui::TextWrapped("%s", _errorMessage.c_str());

    if (ImGui::Button("OK"))
    {
        _errorMessage.clear();
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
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
        _errorMessage = error;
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
        _errorMessage = error;
        return;
    }

    if (floppy)
    {
        ShowStatus("Saved " + fs::path(floppy->GetMountedPath()).filename().string());
    }
}

void Gui::SetFullscreen(const bool fullscreen)
{
    _settings->SetBool("fullscreen", fullscreen);
    _windowChanged = true;
}

void Gui::SetScale(const int scale)
{
    _settings->SetInt("window_scale", scale);
    _settings->SetBool("fullscreen", false);
    _windowChanged = true;
}

void Gui::SetSmooth(const bool smooth)
{
    _settings->SetBool("smooth_scaling", smooth);
    _display->SetSmooth(smooth);
}

const char* Gui::DriveLabel(const int drive)
{
    return drive == 0 ? "A" : "B";
}

const char* Gui::DiskSettingKey(const int drive)
{
    return drive == 0 ? "disk_a_path" : "disk_b_path";
}

void Gui::HelpMarker(const char* text)
{
    ImGui::TextDisabled("(?)");

    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
    {
        return;
    }

    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
