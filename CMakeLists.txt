cmake_minimum_required(VERSION 3.28)
project(Toccata VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_AUTOMOC ON)
add_compile_definitions(QT_NO_KEYWORDS NOMINMAX)

find_package(Qt6 6.10 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 PrintSupport Test)
if(WIN32)
    find_package(Qt6 6.10 REQUIRED COMPONENTS GuiPrivate) # for the title bar, see windowframe.cpp
endif()
find_package(nlohmann_json REQUIRED)
find_package(Catch2 3 REQUIRED)
find_package(pugixml REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

# Our own code is C++; the C files are third-party, so their warnings are not ours to fix.
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/utf-8;/permissive->" "$<$<COMPILE_LANGUAGE:C>:/W0>")
else()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra>" "$<$<COMPILE_LANGUAGE:C>:-w>")
endif()

# Libraries depend only on the ones above them. Qt starts at `platform` and `render`.
function(toccata_library name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LINK" ${ARGN})
    add_library(toccata_${name} STATIC ${ARG_SOURCES})
    target_include_directories(toccata_${name} PUBLIC src)
    target_link_libraries(toccata_${name} PUBLIC ${ARG_LINK})
endfunction()

toccata_library(model
    SOURCES src/model/pitch.cpp src/model/score.cpp src/model/instruments.cpp src/model/edit.cpp
            src/model/notation.cpp src/model/marks.cpp src/model/repeats.cpp)
toccata_library(files
    SOURCES src/files/scorefile.cpp src/files/musicxmlwriter.cpp src/files/musicxmlreader.cpp src/files/mxl.cpp
    LINK toccata_model nlohmann_json::nlohmann_json pugixml::pugixml ZLIB::ZLIB)
toccata_library(commands
    SOURCES src/commands/editor.cpp src/commands/commands.cpp
    LINK toccata_model)
toccata_library(input
    SOURCES src/input/actions.cpp src/input/keymap.cpp src/input/scoretext.cpp src/input/keysettings.cpp src/input/input.cpp
    LINK toccata_commands nlohmann_json::nlohmann_json)
toccata_library(layout
    SOURCES src/layout/layout.cpp
    LINK toccata_model)
toccata_library(playback
    SOURCES src/playback/sequence.cpp src/playback/synth.cpp src/playback/player.cpp
            src/playback/tsf_build.c src/playback/miniaudio_build.c
    LINK toccata_commands Threads::Threads ${CMAKE_DL_LIBS})
target_include_directories(toccata_playback SYSTEM PRIVATE third_party)
toccata_library(platform
    SOURCES src/platform/keys.cpp
    LINK Qt6::Gui)
toccata_library(render
    SOURCES src/render/painter.cpp
    LINK toccata_layout Qt6::Gui)
toccata_library(app
    SOURCES src/app/documents.cpp src/app/appearance.cpp src/app/keyscreen.cpp src/app/printscreen.cpp
            src/app/controller.cpp src/app/preferences.cpp src/app/news.cpp src/app/windowframe.cpp
            src/app/menus.cpp src/app/scoreview.cpp src/app/musicsymbol.cpp src/app/toolicon.cpp src/app/window.cpp
    LINK toccata_files toccata_input toccata_playback toccata_platform toccata_render Qt6::Quick Qt6::QuickControls2
         Qt6::PrintSupport)
if(WIN32)
    target_link_libraries(toccata_app PRIVATE Qt6::GuiPrivate)
endif()
file(GLOB sounds RELATIVE "${CMAKE_SOURCE_DIR}" CONFIGURE_DEPENDS resources/sounds/*.sf3)
qt_add_resources(toccata_app resources
    PREFIX /
    FILES
        src/app/qml/Main.qml src/app/qml/StartPage.qml src/app/qml/NewScorePage.qml
        src/app/qml/ChoiceBox.qml src/app/qml/KeyCap.qml src/app/qml/TextButton.qml
        src/app/qml/CommandPalette.qml src/app/qml/KeysPage.qml src/app/qml/CheatSheet.qml
        src/app/qml/Keypad.qml src/app/qml/SearchBox.qml src/app/qml/PrintPage.qml src/app/theme/Theme.qml
        src/app/qml/AppMenu.qml src/app/qml/MenuEntry.qml src/app/qml/BarButton.qml src/app/qml/BarLine.qml src/app/qml/BarEdge.qml
        src/app/qml/TitleBar.qml src/app/qml/DialogWindow.qml src/app/qml/QuestionBox.qml src/app/qml/PreferencesPage.qml
        src/app/qml/CaptureBox.qml src/app/qml/DialogButtons.qml src/app/qml/ScoreTabs.qml
        src/app/qml/ModeSwitch.qml src/app/qml/KeyGuide.qml src/app/qml/ToolRow.qml src/app/qml/WhatsNew.qml src/app/qml/ScoreTextField.qml
        CHANGELOG.md
        resources/logo/toccata.png
        resources/fonts/Leland.otf resources/fonts/Edwin-Roman.otf resources/fonts/Edwin-Bold.otf
        resources/keymaps/default.json resources/keymaps/musescore.json resources/keymaps/sibelius.json
        ${sounds})

add_executable(Toccata WIN32 src/app/main.cpp)
if(WIN32)
    # The icon of the program file, and the name and version that Windows shows for it.
    configure_file(resources/logo/toccata.rc.in toccata.rc @ONLY)
    target_sources(Toccata PRIVATE "${CMAKE_BINARY_DIR}/toccata.rc")
endif()
target_link_libraries(Toccata PRIVATE toccata_app)
target_compile_definitions(toccata_app PRIVATE TOCCATA_VERSION="${PROJECT_VERSION}")
add_custom_target(run COMMAND Toccata USES_TERMINAL)

enable_testing()
add_executable(toccata_tests
    tests/model_test.cpp
    tests/commands_test.cpp
    tests/input_test.cpp
    tests/keys_test.cpp
    tests/layout_test.cpp
    tests/playback_test.cpp
    tests/files_test.cpp
    tests/editing_test.cpp
    tests/real_scores_test.cpp
    tests/exchange_test.cpp
    tests/pages_test.cpp
    tests/notation_test.cpp
    tests/marks_test.cpp
    tests/signs_test.cpp)
target_link_libraries(toccata_tests PRIVATE toccata_app Catch2::Catch2WithMain)
target_compile_definitions(toccata_tests PRIVATE TOCCATA_RESOURCES="${CMAKE_SOURCE_DIR}/resources")
add_test(NAME unit COMMAND toccata_tests)
set_tests_properties(unit PROPERTIES TIMEOUT 60)

# The real window, driven by simulated keys and mouse.
add_executable(toccata_e2e tests/first_melody_test.cpp tests/safe_to_use_test.cpp
    tests/keyboard_complete_test.cpp tests/real_scores_window_test.cpp
    tests/exchange_window_test.cpp tests/redesign_window_test.cpp
    tests/tabs_window_test.cpp tests/news_window_test.cpp
    tests/marks_window_test.cpp tests/signs_window_test.cpp)
target_link_libraries(toccata_e2e PRIVATE toccata_app Catch2::Catch2 Qt6::Test)
target_compile_definitions(toccata_e2e PRIVATE TOCCATA_VERSION="${PROJECT_VERSION}" TOCCATA_RESOURCES="${CMAKE_SOURCE_DIR}/resources")
add_test(NAME first_melody COMMAND toccata_e2e "~[safe]~[keys]~[real]~[exchange]~[redesign]~[tabs]~[news]~[marks]~[signs]")
add_test(NAME safe_to_use COMMAND toccata_e2e "[safe]")
add_test(NAME keyboard_complete COMMAND toccata_e2e "[keys]")
add_test(NAME real_scores COMMAND toccata_e2e "[real]")
add_test(NAME exchange COMMAND toccata_e2e "[exchange]")
add_test(NAME redesign COMMAND toccata_e2e "[redesign]")
add_test(NAME tabs COMMAND toccata_e2e "[tabs]")
add_test(NAME news COMMAND toccata_e2e "[news]")
add_test(NAME marks COMMAND toccata_e2e "[marks]")
add_test(NAME signs COMMAND toccata_e2e "[signs]")
set_tests_properties(first_melody safe_to_use keyboard_complete real_scores exchange redesign tabs news marks signs PROPERTIES
    TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;TOCCATA_AUDIO=null")

include(cmake/package.cmake)
