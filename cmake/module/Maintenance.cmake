# Copyright (c) 2023-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.

include_guard(GLOBAL)

function(setup_split_debug_script)
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(OBJCOPY ${CMAKE_OBJCOPY})
    set(STRIP ${CMAKE_STRIP})
    configure_file(
      contrib/devtools/split-debug.sh.in split-debug.sh
      FILE_PERMISSIONS OWNER_READ OWNER_EXECUTE
                       GROUP_READ GROUP_EXECUTE
                       WORLD_READ
      @ONLY
    )
  endif()
endfunction()

function(add_windows_deploy_target)
  if(NOT MINGW OR NOT TARGET factorn-qt)
    return()
  endif()

  set(INSTALLER_HAS_WRAPPER 0)
  set(INSTALLER_HAS_DAEMON 0)
  set(INSTALLER_HAS_CLI 0)
  set(INSTALLER_HAS_TX 0)
  set(INSTALLER_HAS_WALLET_TOOL 0)
  set(INSTALLER_HAS_UTIL 0)
  if(TARGET factorn)
    set(INSTALLER_HAS_WRAPPER 1)
  endif()
  if(TARGET factornd)
    set(INSTALLER_HAS_DAEMON 1)
  endif()
  if(TARGET factorn-cli)
    set(INSTALLER_HAS_CLI 1)
  endif()
  if(TARGET factorn-tx)
    set(INSTALLER_HAS_TX 1)
  endif()
  if(TARGET factorn-wallet)
    set(INSTALLER_HAS_WALLET_TOOL 1)
  endif()
  if(TARGET factorn-util)
    set(INSTALLER_HAS_UTIL 1)
  endif()

  configure_file(${PROJECT_SOURCE_DIR}/cmake/script/GenerateWindowsInstaller.cmake.in ${PROJECT_BINARY_DIR}/GenerateWindowsInstaller.cmake USE_SOURCE_PERMISSIONS @ONLY)

  set(installer_targets)
  set(installer_strip_commands)
  foreach(target IN ITEMS factorn-qt factorn factornd factorn-cli factorn-tx factorn-wallet factorn-util)
    if(TARGET ${target})
      list(APPEND installer_targets ${target})
      list(APPEND installer_strip_commands COMMAND ${CMAKE_STRIP} $<TARGET_FILE:${target}> -o release/$<TARGET_FILE_NAME:${target}>)
    endif()
  endforeach()

  add_custom_command(
    OUTPUT ${PROJECT_BINARY_DIR}/factor-win64-setup.exe
    WORKING_DIRECTORY ${PROJECT_BINARY_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory release
    ${installer_strip_commands}
    COMMAND ${CMAKE_COMMAND} -D BIN_DIR=release -P GenerateWindowsInstaller.cmake
    DEPENDS ${installer_targets}
    VERBATIM
  )
  add_custom_target(deploy DEPENDS ${PROJECT_BINARY_DIR}/factor-win64-setup.exe)
endfunction()

function(add_macos_deploy_target)
  if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND TARGET factorn-qt)
    set(macos_app "FACTOR-Qt.app")
    # Populate Contents subdirectory.
    configure_file(${PROJECT_SOURCE_DIR}/share/qt/Info.plist.in ${macos_app}/Contents/Info.plist NO_SOURCE_PERMISSIONS)
    file(CONFIGURE OUTPUT ${macos_app}/Contents/PkgInfo CONTENT "APPL????")
    # Populate Contents/Resources subdirectory.
    file(CONFIGURE OUTPUT ${macos_app}/Contents/Resources/empty.lproj CONTENT "")
    configure_file(${PROJECT_SOURCE_DIR}/src/qt/res/icons/factor.icns ${macos_app}/Contents/Resources/factor.icns NO_SOURCE_PERMISSIONS COPYONLY)
    file(CONFIGURE OUTPUT ${macos_app}/Contents/Resources/Base.lproj/InfoPlist.strings
      CONTENT "{ CFBundleDisplayName = \"@CLIENT_NAME@\"; CFBundleName = \"@CLIENT_NAME@\"; }"
    )

    add_custom_command(
      OUTPUT ${PROJECT_BINARY_DIR}/${macos_app}/Contents/MacOS/FACTOR-Qt
      COMMAND ${CMAKE_COMMAND} --install ${PROJECT_BINARY_DIR} --config $<CONFIG> --component factorn-qt --prefix ${macos_app}/Contents/MacOS --strip
      COMMAND ${CMAKE_COMMAND} -E rename ${macos_app}/Contents/MacOS/bin/$<TARGET_FILE_NAME:factorn-qt> ${macos_app}/Contents/MacOS/FACTOR-Qt
      COMMAND ${CMAKE_COMMAND} -E rm -rf ${macos_app}/Contents/MacOS/bin
      COMMAND ${CMAKE_COMMAND} -E rm -rf ${macos_app}/Contents/MacOS/share
      VERBATIM
    )

    set(macos_zip "factor-macos-app")
    if(CMAKE_HOST_APPLE)
      add_custom_command(
        OUTPUT ${PROJECT_BINARY_DIR}/${macos_zip}.zip
        COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/contrib/macdeploy/macdeployqtplus ${macos_app} -translations-dir=${QT_TRANSLATIONS_DIR} -zip=${macos_zip}
        DEPENDS ${PROJECT_BINARY_DIR}/${macos_app}/Contents/MacOS/FACTOR-Qt
        VERBATIM
      )
      add_custom_target(deploydir
        DEPENDS ${PROJECT_BINARY_DIR}/${macos_zip}.zip
      )
      add_custom_target(deploy
        DEPENDS ${PROJECT_BINARY_DIR}/${macos_zip}.zip
      )
    else()
      add_custom_command(
        OUTPUT ${PROJECT_BINARY_DIR}/dist/${macos_app}/Contents/MacOS/FACTOR-Qt
        COMMAND ${CMAKE_COMMAND} -E env OBJDUMP=${CMAKE_OBJDUMP} $<TARGET_FILE:Python3::Interpreter> ${PROJECT_SOURCE_DIR}/contrib/macdeploy/macdeployqtplus ${macos_app} -translations-dir=${QT_TRANSLATIONS_DIR}
        DEPENDS ${PROJECT_BINARY_DIR}/${macos_app}/Contents/MacOS/FACTOR-Qt
        VERBATIM
      )
      add_custom_target(deploydir
        DEPENDS ${PROJECT_BINARY_DIR}/dist/${macos_app}/Contents/MacOS/FACTOR-Qt
      )

      find_program(ZIP_EXECUTABLE zip)
      if(NOT ZIP_EXECUTABLE)
        add_custom_target(deploy
          COMMAND ${CMAKE_COMMAND} -E echo "Error: ZIP not found"
        )
      else()
        add_custom_command(
          OUTPUT ${PROJECT_BINARY_DIR}/dist/${macos_zip}.zip
          WORKING_DIRECTORY dist
          COMMAND ${PROJECT_SOURCE_DIR}/cmake/script/macos_zip.sh ${ZIP_EXECUTABLE} ${macos_zip}.zip
          VERBATIM
        )
        add_custom_target(deploy
          DEPENDS ${PROJECT_BINARY_DIR}/dist/${macos_zip}.zip
        )
      endif()
    endif()
    add_dependencies(deploydir factorn-qt)
    add_dependencies(deploy deploydir)
  endif()
endfunction()
