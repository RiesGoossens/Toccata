# `pixi run package` puts a folder in dist/ that runs without any developer tools (Windows only).
if(NOT WIN32)
    return()
endif()

install(TARGETS Toccata RUNTIME DESTINATION .)
install(FILES LICENSE DESTINATION . RENAME LICENSE.txt)
install(FILES CHANGELOG.md DESTINATION .)
install(FILES THIRD_PARTY.md third_party/LGPL-3.0.txt DESTINATION licenses)
install(FILES third_party/tsf/LICENSE DESTINATION licenses/TinySoundFont)
install(FILES third_party/miniaudio/LICENSE DESTINATION licenses/miniaudio)
install(FILES third_party/lucide/LICENSE DESTINATION licenses/Lucide)
install(FILES resources/fonts/Leland-OFL.txt DESTINATION licenses/Leland)
install(FILES resources/fonts/Edwin-OFL.txt DESTINATION licenses/Edwin)
install(FILES resources/sounds/LICENSE.txt DESTINATION licenses/SoundFont)

file(TO_CMAKE_PATH "$ENV{CONDA_PREFIX}" env_dir)
install(CODE "
    set(env_dir \"${env_dir}\")
")
install(SCRIPT cmake/deploy_windows.cmake)
