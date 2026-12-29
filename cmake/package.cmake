# `pixi run package` puts a folder in dist/ that runs without any developer tools (Windows only).
if(NOT WIN32)
    return()
endif()

install(TARGETS Toccata RUNTIME DESTINATION .)
install(FILES
    THIRD_PARTY.md third_party/LGPL-3.0.txt third_party/GPL-3.0.txt
    DESTINATION licenses)
install(FILES third_party/tsf/LICENSE DESTINATION licenses/TinySoundFont)
install(FILES third_party/miniaudio/LICENSE DESTINATION licenses/miniaudio)
install(FILES resources/fonts/Bravura-OFL.txt DESTINATION licenses/Bravura)
install(FILES resources/sounds/strings-LICENSE.txt DESTINATION licenses/SoundFont)

find_program(WINDEPLOYQT NAMES windeployqt6 windeployqt REQUIRED)
file(TO_CMAKE_PATH "$ENV{CONDA_PREFIX}" env_dir)
install(CODE "
    set(windeployqt \"${WINDEPLOYQT}\")
    set(qml_dir \"${CMAKE_SOURCE_DIR}/src/app/qml\")
    set(env_dir \"${env_dir}\")
")
install(SCRIPT cmake/deploy_windows.cmake)
