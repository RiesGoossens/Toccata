# Collects the DLLs that Toccata.exe needs, and their licences.
cmake_policy(SET CMP0207 NEW)
get_filename_component(app "${CMAKE_INSTALL_PREFIX}" ABSOLUTE)

# The Qt parts that the app loads while running. Add to this list when QML imports something new;
# the build starts the packaged app, so a missing entry fails there. (windeployqt cannot be used:
# it does not find its helper programs in conda-forge's folders.)
set(qt "${env_dir}/Library/lib/qt6")
file(COPY "${qt}/plugins/platforms/qwindows.dll" DESTINATION "${app}/plugins/platforms")
file(COPY "${qt}/plugins/printsupport/windowsprintersupport.dll" DESTINATION "${app}/plugins/printsupport")
file(COPY "${qt}/qml/QtQml" DESTINATION "${app}/qml")
file(GLOB quick "${qt}/qml/QtQuick/*.*" "${qt}/qml/QtQuick/qmldir")
file(COPY ${quick} "${qt}/qml/QtQuick/Window" "${qt}/qml/QtQuick/Layouts" "${qt}/qml/QtQuick/Templates"
    DESTINATION "${app}/qml/QtQuick")
file(GLOB controls "${qt}/qml/QtQuick/Controls/*.*" "${qt}/qml/QtQuick/Controls/qmldir")
file(COPY ${controls} "${qt}/qml/QtQuick/Controls/Basic" "${qt}/qml/QtQuick/Controls/impl"
    DESTINATION "${app}/qml/QtQuick/Controls")
file(COPY "${qt}/qml/QtQuick/Dialogs" DESTINATION "${app}/qml/QtQuick")
file(COPY "${qt}/qml/Qt/labs/folderlistmodel" DESTINATION "${app}/qml/Qt/labs")
file(WRITE "${app}/qt.conf" "[Paths]\nPrefix = .\nPlugins = plugins\nQmlImports = qml\n")

# The DLLs that all of these need.
file(GLOB_RECURSE binaries "${app}/*.dll")
file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES "${app}/Toccata.exe"
    LIBRARIES ${binaries}
    RESOLVED_DEPENDENCIES_VAR found
    UNRESOLVED_DEPENDENCIES_VAR missing
    CONFLICTING_DEPENDENCIES_PREFIX conflict
    DIRECTORIES "${env_dir}/Library/bin" "${env_dir}"
    PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-"
    POST_EXCLUDE_REGEXES ".*[/\\\\][Ss]ystem32[/\\\\].*" ".*[/\\\\][Ww]in[Ss]x[Ss][/\\\\].*")
foreach(dll IN LISTS found conflict_FILENAMES)
    get_filename_component(name "${dll}" NAME)
    if(NOT EXISTS "${app}/${name}")
        find_file(from_env "${name}" PATHS "${env_dir}/Library/bin" "${env_dir}" NO_DEFAULT_PATH NO_CACHE)
        if(from_env)
            file(COPY "${from_env}" DESTINATION "${app}")
        endif()
        unset(from_env)
    endif()
endforeach()
# The C++ runtime can also be on the build machine's System32; ship it, users may not have it.
foreach(name vcruntime140.dll vcruntime140_1.dll msvcp140.dll msvcp140_1.dll msvcp140_2.dll)
    find_file(runtime "${name}" PATHS "${env_dir}/Library/bin" "${env_dir}" NO_DEFAULT_PATH NO_CACHE)
    if(NOT runtime)
        message(FATAL_ERROR "${name} was not found.")
    endif()
    file(COPY "${runtime}" DESTINATION "${app}")
    unset(runtime)
endforeach()
if(missing)
    message(FATAL_ERROR "Not found: ${missing}")
endif()

# Copy the licences of every package that a shipped DLL came from.
file(GLOB shipped RELATIVE "${app}" "${app}/*.dll")
file(GLOB packages "${env_dir}/conda-meta/*.json")
foreach(package IN LISTS packages)
    file(READ "${package}" json)
    set(used FALSE)
    foreach(dll IN LISTS shipped)
        string(FIND "${json}" "/${dll}\"" in_library)
        string(FIND "${json}" "\"${dll}\"" in_root)
        if(in_library GREATER -1 OR in_root GREATER -1)
            set(used TRUE)
            break()
        endif()
    endforeach()
    if(used)
        string(JSON name GET "${json}" name)
        string(JSON folder ERROR_VARIABLE error GET "${json}" extracted_package_dir)
        file(TO_CMAKE_PATH "${folder}" folder)
        if(EXISTS "${folder}/info/licenses")
            file(COPY "${folder}/info/licenses/" DESTINATION "${app}/licenses/${name}")
        else()
            message(FATAL_ERROR "No licence files found for ${name}")
        endif()
    endif()
endforeach()
if(NOT EXISTS "${app}/licenses/qt6-main")
    message(FATAL_ERROR "The licences of Qt and its libraries were not copied.")
endif()
file(GLOB licences RELATIVE "${app}/licenses" "${app}/licenses/*")
list(JOIN licences " " licences)
message(STATUS "Licences: ${licences}")
list(JOIN shipped " " shipped)
message(STATUS "DLLs next to the app: ${shipped}")
