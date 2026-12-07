
project(
    'ColorCue Emu',
    'cpp',
    version: '0.0.2',
    meson_version: '>=0.56.0',
    default_options: [
        'c_std=c2a',
        'cpp_std=c++2a'
    ]
)

# ------------------------------------------------------------
# Installation directories
# ------------------------------------------------------------

bindir = get_option('bindir')
libdir = get_option('libdir')
datadir = get_option('datadir')

app_id = 'com.poketrirx.ColorCueEmu'

app_datadir = join_paths(datadir, 'colorcue-emu')
plugin_dir = join_paths(libdir, 'colorcue-emu', 'plugins')

# ------------------------------------------------------------
# Shared dependencies
# ------------------------------------------------------------

publicHeaderLib = declare_dependency(
    include_directories: include_directories('include'),
    dependencies: [
        dependency('boost', modules: ['filesystem', 'json'])
    ]
)

testHeaderLib = declare_dependency(
    include_directories: include_directories('test')
)

# ------------------------------------------------------------
# Build options
# ------------------------------------------------------------

build_tests = get_option('build_tests')
build_sfml = get_option('build_sfml')

# ------------------------------------------------------------
# Memory implementation
# ------------------------------------------------------------

memoryImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Memory',
        [
            'src/Compucolor.Impl.Memory/PluginFactory.cpp',
            'src/Compucolor.Impl.Memory/VectorMemory.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    memoryImplTests = executable(
        'Compucolor.Impl.Tests.Memory',
        [
            'test/Compucolor.Impl.Tests.Memory/main.cpp',
            'test/Compucolor.Impl.Tests.Memory/VectorMemoryTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            dependency('gmock'),
            publicHeaderLib,
            testHeaderLib,
            memoryImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Memory/'
    )

    test('Compucolor.Impl.Tests.Memory', memoryImplTests)
endif

# ------------------------------------------------------------
# Intel 8080 implementation
# ------------------------------------------------------------

intel8080ImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Intel8080',
        [
            'src/Compucolor.Impl.Intel8080/PluginFactory.cpp',
            'src/Compucolor.Impl.Intel8080/Intel8080.cpp',
            'src/Compucolor.Impl.Intel8080/Intel8080Emulator.cpp',
            'src/Compucolor.Impl.Intel8080/Intel8080EmulatorContext.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    intel8080ImplTests = executable(
        'Compucolor.Impl.Tests.Intel8080',
        [
            'test/Compucolor.Impl.Tests.Intel8080/main.cpp',
            'test/Compucolor.Impl.Tests.Intel8080/Intel8080EmulatorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            dependency('gmock'),
            publicHeaderLib,
            testHeaderLib,
            intel8080ImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Intel8080/'
    )

    test('Compucolor.Impl.Tests.Intel8080', intel8080ImplTests)
endif

# ------------------------------------------------------------
# SMC5027 implementation
# ------------------------------------------------------------

smc5027ImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Smc5027',
        [
            'src/Compucolor.Impl.Smc5027/PluginFactory.cpp',
            'src/Compucolor.Impl.Smc5027/Smc5027Emulator.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    smc5027ImplTests = executable(
        'Compucolor.Impl.Tests.Smc5027',
        [
            'test/Compucolor.Impl.Tests.Smc5027/main.cpp',
            'test/Compucolor.Impl.Tests.Smc5027/Smc5027EmulatorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            dependency('gmock'),
            publicHeaderLib,
            testHeaderLib,
            smc5027ImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Smc5027/'
    )

    test('Compucolor.Impl.Tests.Smc5027', smc5027ImplTests)
endif

# ------------------------------------------------------------
# TMS5501 implementation
# ------------------------------------------------------------

tms5501ImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Tms5501',
        [
            'src/Compucolor.Impl.Tms5501/PluginFactory.cpp',
            'src/Compucolor.Impl.Tms5501/Tms5501Emulator.cpp',
            'src/Compucolor.Impl.Tms5501/Tms5501EmulatorContext.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    tms5501ImplTests = executable(
        'Compucolor.Impl.Tests.Tms5501',
        [
            'test/Compucolor.Impl.Tests.Tms5501/main.cpp',
            'test/Compucolor.Impl.Tests.Tms5501/Tms5501EmulatorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            dependency('gmock'),
            publicHeaderLib,
            testHeaderLib,
            tms5501ImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Tms5501/'
    )

    test('Compucolor.Impl.Tests.Tms5501', tms5501ImplTests)
endif

# ------------------------------------------------------------
# CRT implementation
# ------------------------------------------------------------

crtImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Crt',
        [
            'src/Compucolor.Impl.Crt/PluginFactory.cpp',
            'src/Compucolor.Impl.Crt/FontRom.cpp',
            'src/Compucolor.Impl.Crt/CrtEmulator.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    crtImplTests = executable(
        'Compucolor.Impl.Tests.Crt',
        [
            'test/Compucolor.Impl.Tests.Crt/main.cpp',
            'test/Compucolor.Impl.Tests.Crt/CrtEmulatorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            dependency('gmock'),
            publicHeaderLib,
            testHeaderLib,
            crtImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Crt/'
    )

    test('Compucolor.Impl.Tests.Crt', crtImplTests)
endif

# ------------------------------------------------------------
# Floppy implementation
# ------------------------------------------------------------

floppyImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Floppy',
        [
            'src/Compucolor.Impl.Floppy/PluginFactory.cpp',
            'src/Compucolor.Impl.Floppy/FloppyEmulator.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    floppyImplTests = executable(
        'Compucolor.Impl.Tests.Floppy',
        [
            'test/Compucolor.Impl.Tests.Floppy/main.cpp',
            'test/Compucolor.Impl.Tests.Floppy/FloppyEmulatorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            publicHeaderLib,
            testHeaderLib,
            floppyImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Floppy/'
    )

    test('Compucolor.Impl.Tests.Floppy', floppyImplTests)
endif

# ------------------------------------------------------------
# Keyboard implementation
# ------------------------------------------------------------

keyboardImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Keyboard',
        [
            'src/Compucolor.Impl.Keyboard/PluginFactory.cpp',
            'src/Compucolor.Impl.Keyboard/KeyboardEmulator.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    keyboardImplTests = executable(
        'Compucolor.Impl.Tests.Keyboard',
        [
            'test/Compucolor.Impl.Tests.Keyboard/main.cpp',
            'test/Compucolor.Impl.Tests.Keyboard/KeyboardEmulatorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            publicHeaderLib,
            testHeaderLib,
            keyboardImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Keyboard/'
    )

    test('Compucolor.Impl.Tests.Keyboard', keyboardImplTests)
endif

# ------------------------------------------------------------
# Joystick implementation
# ------------------------------------------------------------

joystickImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Joystick',
        [
            'src/Compucolor.Impl.Joystick/PluginFactory.cpp',
            'src/Compucolor.Impl.Joystick/JoystickEmulator.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    joystickImplTests = executable(
        'Compucolor.Impl.Tests.Joystick',
        [
            'test/Compucolor.Impl.Tests.Joystick/main.cpp',
            'test/Compucolor.Impl.Tests.Joystick/JoystickEmulatorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            publicHeaderLib,
            testHeaderLib,
            joystickImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Joystick/'
    )

    test('Compucolor.Impl.Tests.Joystick', joystickImplTests)
endif

# ------------------------------------------------------------
# Scheduler implementation
# ------------------------------------------------------------

schedulerImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Scheduler',
        [
            'src/Compucolor.Impl.Scheduler/PluginFactory.cpp',
            'src/Compucolor.Impl.Scheduler/Scheduler.cpp',
            'src/Compucolor.Impl.Scheduler/ScheduledTask.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

# ------------------------------------------------------------
# Logger implementation
# ------------------------------------------------------------

loggerImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Logger',
        [
            'src/Compucolor.Impl.Logger/PluginFactory.cpp',
            'src/Compucolor.Impl.Logger/Logger.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

# ------------------------------------------------------------
# Compucolor implementation
# ------------------------------------------------------------

compucolorImplLib = declare_dependency(
    link_with: shared_library(
        'Compucolor.Impl.Compucolor',
        [
            'src/Compucolor.Impl.Compucolor/PluginFactory.cpp',
            'src/Compucolor.Impl.Compucolor/CompucolorEmulator.cpp',
            'src/Compucolor.Impl.Compucolor/CompucolorIntel8080Bus.cpp',
            'src/Compucolor.Impl.Compucolor/Roms.cpp'
        ],
        dependencies: [
            publicHeaderLib
        ],
        install: true,
        install_dir: plugin_dir
    )
)

if build_tests
    compucolorImplTests = executable(
        'Compucolor.Impl.Tests.Compucolor',
        [
            'test/Compucolor.Impl.Tests.Compucolor/main.cpp',
            'test/Compucolor.Impl.Tests.Compucolor/CompucolorIntel8080BusTests.cpp',
            'test/Compucolor.Impl.Tests.Compucolor/CompucolorEmulatorTests.cpp',
            'test/Compucolor.Impl.Tests.Compucolor/CompucolorEmulatorProcessorTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            dependency('gmock'),
            publicHeaderLib,
            testHeaderLib,
            compucolorImplLib
        ],
        include_directories: 'src/Compucolor.Impl.Compucolor/'
    )

    test('Compucolor.Impl.Tests.Compucolor', compucolorImplTests)
endif

# ------------------------------------------------------------
# Application shared implementation
#
# Deliberately SFML-free. GTK, headless replay and tests share
# this library.
# ------------------------------------------------------------

appIncludeDirs = include_directories(
    'src/Compucolor.Impl.App.Sfml',
    'src/Compucolor.Impl.Compucolor',
    'src/Compucolor.Impl.Crt',
    'src/Compucolor.Impl.Floppy',
    'src/Compucolor.Impl.Intel8080',
    'src/Compucolor.Impl.Joystick',
    'src/Compucolor.Impl.Keyboard',
    'src/Compucolor.Impl.Logger',
    'src/Compucolor.Impl.Memory',
    'src/Compucolor.Impl.Smc5027',
    'src/Compucolor.Impl.Tms5501'
)

appImplDeps = [
    memoryImplLib,
    intel8080ImplLib,
    keyboardImplLib,
    joystickImplLib,
    floppyImplLib,
    smc5027ImplLib,
    tms5501ImplLib,
    crtImplLib,
    loggerImplLib,
    compucolorImplLib,
    dependency('threads')
]

appSharedLib = static_library(
    'Compucolor.Impl.App',
    [
        'src/Compucolor.Impl.App/AsciiKeyMap.cpp',
        'src/Compucolor.Impl.App/Configuration.cpp',
        'src/Compucolor.Impl.App/CrtEffects.cpp',
        'src/Compucolor.Impl.App/DebugDisassembler.cpp',
        'src/Compucolor.Impl.App/DebugHub.cpp',
        'src/Compucolor.Impl.App/DebugMonitor.cpp',
        'src/Compucolor.Impl.App/InputRecorder.cpp',
        'src/Compucolor.Impl.App/InputTimeline.cpp',
        'src/Compucolor.Impl.App/JoystickMouseMapper.cpp',
        'src/Compucolor.Impl.App/JsonlDebugSink.cpp',
        'src/Compucolor.Impl.App/OnScreenKeyMap.cpp',
        'src/Compucolor.Impl.App/ProgramArguments.cpp',
        'src/Compucolor.Impl.App/ReplayBundle.cpp',
        'src/Compucolor.Impl.App/ReplayInputSink.cpp',
        'src/Compucolor.Impl.App/ReplayKeyNames.cpp',
        'src/Compucolor.Impl.App/Settings.cpp',
        'src/Compucolor.Impl.App/SoundSynth.cpp',
        'src/Compucolor.Impl.App/TraceFilterConfig.cpp'
    ],
    dependencies: [publicHeaderLib] + appImplDeps,
    include_directories: appIncludeDirs
)

appSharedDep = declare_dependency(
    link_with: appSharedLib,
    dependencies: [publicHeaderLib] + appImplDeps,
    include_directories: appIncludeDirs
)

# ------------------------------------------------------------
# Headless application implementation
# ------------------------------------------------------------

appHeadlessLib = static_library(
    'Compucolor.Impl.App.Headless',
    [
        'src/Compucolor.Impl.App.Headless/HeadlessEmulatorFactory.cpp',
        'src/Compucolor.Impl.App.Headless/ManualScheduler.cpp',
        'src/Compucolor.Impl.App.Headless/ReplayRunner.cpp',
        'src/Compucolor.Impl.App.Headless/StateHash.cpp'
    ],
    dependencies: [appSharedDep],
    include_directories: appIncludeDirs
)

appHeadlessDep = declare_dependency(
    link_with: appHeadlessLib,
    dependencies: [appSharedDep],
    include_directories: appIncludeDirs
)

executable(
    'Compucolor.Impl.App.Headless',
    [
        'src/Compucolor.Impl.App.Headless/replay_main.cpp'
    ],
    dependencies: [appHeadlessDep],
    install: true,
    install_dir: bindir
)

# ------------------------------------------------------------
# Replay tests
# ------------------------------------------------------------

if build_tests
    replayTests = executable(
        'Compucolor.Impl.Tests.Replay',
        [
            'test/Compucolor.Impl.Tests.Replay/main.cpp',
            'test/Compucolor.Impl.Tests.Replay/ReplayTypesTests.cpp',
            'test/Compucolor.Impl.Tests.Replay/ManualSchedulerTests.cpp',
            'test/Compucolor.Impl.Tests.Replay/ReplayRunnerTests.cpp',
            'test/Compucolor.Impl.Tests.Replay/InputRecorderTests.cpp',
            'test/Compucolor.Impl.Tests.Replay/ReplayInputSinkTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            dependency('gmock'),
            appHeadlessDep,
            testHeaderLib
        ]
    )

    test('Compucolor.Impl.Tests.Replay', replayTests)
endif

# ------------------------------------------------------------
# Application settings tests
# ------------------------------------------------------------

if build_tests
    appSettingsTests = executable(
        'Compucolor.Impl.Tests.App',
        [
            'test/Compucolor.Impl.Tests.App/main.cpp',
            'test/Compucolor.Impl.Tests.App/SettingsTests.cpp',
            'test/Compucolor.Impl.Tests.App/HotkeysTests.cpp',
            'test/Compucolor.Impl.Tests.App/CrtEffectsTests.cpp',
            'test/Compucolor.Impl.Tests.App/AsciiKeyMapTests.cpp',
            'test/Compucolor.Impl.Tests.App/OnScreenKeyMapTests.cpp',
            'test/Compucolor.Impl.Tests.App/JoystickMouseMapperTests.cpp',
            'test/Compucolor.Impl.Tests.App/SoundSynthTests.cpp',
            'test/Compucolor.Impl.Tests.App/DebugDisassemblerTests.cpp',
            'test/Compucolor.Impl.Tests.App/DebugMonitorTests.cpp',
            'test/Compucolor.Impl.Tests.App/DebugHubTests.cpp',
            'test/Compucolor.Impl.Tests.App/JsonlDebugSinkTests.cpp',
            'test/Compucolor.Impl.Tests.App/ProgramArgumentsTests.cpp',
            'test/Compucolor.Impl.Tests.App/TraceFilterConfigTests.cpp'
        ],
        dependencies: [
            dependency('gtest'),
            publicHeaderLib,
            appSharedDep,
            testHeaderLib
        ],
        include_directories: appIncludeDirs
    )

    test('Compucolor.Impl.Tests.App', appSettingsTests)
endif

# ------------------------------------------------------------
# SFML application
#
# Optional. Can be disabled for the GTK Flatpak build.
# ------------------------------------------------------------

if build_sfml

    sfmlGraphicsDep = dependency('sfml-graphics')

    # The imgui-sfml wrap looks up SFML as 'sfml'.
    # Reuse the system SFML instead of building another.
    meson.override_dependency('sfml', sfmlGraphicsDep)

    # Configure imgui as a static library.
    imguiDep = dependency(
        'imgui',
        fallback: ['imgui', 'imgui_dep'],
        default_options: ['default_library=static']
    )

    imguiSfmlDep = dependency(
        'imgui-sfml',
        fallback: ['imgui-sfml', 'imgui_sfml_dep'],
        default_options: ['default_library=static']
    )

    executable(
        'Compucolor.Impl.App.Sfml',
        [
            'src/Compucolor.Impl.App.Sfml/AudioOutput.cpp',
            'src/Compucolor.Impl.App.Sfml/Display.cpp',
            'src/Compucolor.Impl.App.Sfml/ErrorHandler.cpp',
            'src/Compucolor.Impl.App.Sfml/Gui.cpp',
            'src/Compucolor.Impl.App.Sfml/KeyboardTranslator.cpp',
            'src/Compucolor.Impl.App.Sfml/main.cpp',
            'src/Compucolor.Impl.App.Sfml/Program.cpp'
        ],
        cpp_args: ['-UIMGUI_API'],
        dependencies: [
            sfmlGraphicsDep,
            dependency('sfml-audio'),
            imguiSfmlDep,
            dependency('threads'),
            publicHeaderLib,
            appSharedDep
        ],
        install: true,
        install_dir: bindir
    )

endif

# ------------------------------------------------------------
# GTK application
# ------------------------------------------------------------

gtkDep = dependency('gtk4')
gstreamerDep = dependency('gstreamer-1.0')
gstreamerAppDep = dependency('gstreamer-app-1.0')

executable(
    'Compucolor.Impl.App.Gtk',
    [
        'src/Compucolor.Impl.App.Gtk/AudioOutput.cpp',
        'src/Compucolor.Impl.App.Gtk/Display.cpp',
        'src/Compucolor.Impl.App.Gtk/Gui.cpp',
        'src/Compucolor.Impl.App.Gtk/KeyboardTranslator.cpp',
        'src/Compucolor.Impl.App.Gtk/main.cpp',
        'src/Compucolor.Impl.App.Gtk/Program.cpp'
    ],
    dependencies: [
        gtkDep,
        gstreamerDep,
        gstreamerAppDep,
        dependency('threads'),
        publicHeaderLib,
        appSharedDep
    ],
    install: true,
    install_dir: bindir
)

# ------------------------------------------------------------
# Application data
# ------------------------------------------------------------

install_data(
    'data/app.config',
    install_dir: app_datadir
)

install_subdir(
    'data/roms',
    install_dir: app_datadir
)

install_subdir(
    'data/disks',
    install_dir: app_datadir
)

# ------------------------------------------------------------
# Helper scripts
# ------------------------------------------------------------

install_data(
    'data/cc2_emu.sh',
    'data/cc2_emu2.sh',
    'data/cc2_replay.sh',
    install_dir: bindir,
    install_mode: 'rwxr-xr-x'
)

# ------------------------------------------------------------
# Desktop integration
# ------------------------------------------------------------

install_data(
    'packaging/com.poketrirx.ColorCueEmu.desktop',
    install_dir: join_paths(datadir, 'applications')
)

install_data(
    'packaging/com.poketrirx.ColorCueEmu.metainfo.xml',
    install_dir: join_paths(datadir, 'metainfo')
)

install_data(
    'packaging/icons/scalable/com.poketrirx.ColorCueEmu.svg',
    install_dir: join_paths(
        datadir,
        'icons',
        'hicolor',
        'scalable',
        'apps'
    )
)

install_data(
    'packaging/icons/512x512/com.poketrirx.ColorCueEmu.png',
    install_dir: join_paths(
        datadir,
        'icons',
        'hicolor',
        '512x512',
        'apps'
    )
)

# ------------------------------------------------------------
# Development checks
# ------------------------------------------------------------

python = find_program('python3')

checker = meson.project_source_root() / 'scripts' / 'check_imports.py'

custom_target(
    'check_parent_includes',
    output: 'check_parent_includes.stamp',
    command: [
        python,
        checker,
        meson.current_source_dir()
    ],
    build_by_default: true
)
