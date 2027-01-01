# Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
# SPDX-FileCopyrightText: 2024 - 2025 Chris Rizzitello <sithlord48@gmail.com>
# SPDX-FileCopyrightText: 2024 Symless Ltd
# SPDX-License-Identifier: MIT

if(APPLE)
  set(target Deskflow)
else()
  set(target deskflow)
endif()

set(CMAKE_INCLUDE_CURRENT_DIR ON)

if(WIN32)
  set(EXE_DESCRIPTION "${WINDOWS_PRODUCT_NAME} GUI configuration tool")
  set(EXE_ICON "IDI_ICON1 ICON DISCARDABLE \"${WINDOWS_PRODUCT_ICON}\" ")
  set(WINDOWS_ORIGINAL_FILENAME "${target}.exe")
  if(DESKFLOW_BRIDGE)
    set(WINDOWS_ORIGINAL_FILENAME "DeskflowUI.dll")
  endif()
  configure_file(${CMAKE_SOURCE_DIR}/src/apps/res/windows.rc.in deskflow.rc)
  set(platform_extra deskflow.rc)
elseif(APPLE)
  #setup our bundle plist file
  set(BUNDLE_EXECUTABLE_NAME "${target}")
  set(BUNDLE_BUNDLE_NAME "${target}")
  set(BUNDLE_DISPLAY_NAME "${target}")
  set(BUNDLE_GUI_IDENTIFIER "org.deskflow.deskflow")
  set(BUNDLE_ICON_FILE ${target}.icns)
  set(BUNDLE_INFO_STRING "${CMAKE_PROJECT_DESCRIPTION}")
  set(BUNDLE_COPYRIGHT "${CMAKE_PROJECT_COPYRIGHT}")

  configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/../res/deskflow.plist.in
    ${CMAKE_CURRENT_BINARY_DIR}/deskflow.plist
    @ONLY
  )

  file(COPY_FILE
    ${PROJECT_SOURCE_DIR}/LICENSES/LicenseRef-OpenSSL-Exception.txt
    ${CMAKE_CURRENT_BINARY_DIR}/LICENSE_EXCEPTION
    ONLY_IF_DIFFERENT
  )

  set(platform_extra ../res/Deskflow.icns ${CMAKE_SOURCE_DIR}/LICENSE ${CMAKE_CURRENT_BINARY_DIR}/LICENSE_EXCEPTION)
  set_source_files_properties(${platform_extra} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
endif()

if(WIN32 AND DESKFLOW_BRIDGE)
  add_library(deskflow SHARED ${platform_extra} ../res/deskflow.qrc deskflow-gui.cpp bridge/DesktopPoint.cpp)
  set(brand_dir "${CMAKE_SOURCE_DIR}/src/apps/res/brand")
  qt_add_resources(deskflow "desktwirl_brand" PREFIX "/brand" BASE "${brand_dir}"
    FILES "${brand_dir}/DeskTwirl.svg" "${brand_dir}/DeskTwirl-Dark.svg"
          "${brand_dir}/DeskTwirl-Logo.svg" "${brand_dir}/DeskTwirl-Logo-Dark.svg")
  set_target_properties(deskflow PROPERTIES OUTPUT_NAME DeskflowUI LINK_FLAGS "/NODEFAULTLIB:LIBCMT")
  target_link_libraries(deskflow gui common Qt6::Core Qt6::Widgets Qt6::Network)
  set(csc "$ENV{WINDIR}/Microsoft.NET/Framework64/v4.0.30319/csc.exe")
  file(GLOB bridge_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/bridge/*.cs")
  set(exe "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/DeskTwirl.exe")
  set(icon "${WINDOWS_PRODUCT_ICON}")
  file(TO_NATIVE_PATH "${exe}" exe_native)
  file(TO_NATIVE_PATH "${icon}" icon_native)
  add_custom_command(OUTPUT "${exe}" "${exe}.config"
    COMMAND "${csc}" /nologo /codepage:65001 /platform:x64 /target:winexe /optimize+
      /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:Microsoft.CSharp.dll /r:System.IO.Compression.dll /r:System.Web.Extensions.dll /r:System.ServiceProcess.dll
      "/out:${exe_native}" "/win32icon:${icon_native}" "*.cs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/bridge/DeskflowBridge.exe.config" "${exe}.config"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bridge"
    DEPENDS ${bridge_sources} bridge/DeskflowBridge.exe.config "${icon}" VERBATIM)
  add_custom_target(DeskTwirl ALL DEPENDS deskflow "${exe}" "${exe}.config")
  add_custom_target(DeskflowBridge DEPENDS DeskTwirl) # Previous build command
  return()
endif()

add_executable(${target} WIN32 MACOSX_BUNDLE
  ${platform_extra}
  ../res/deskflow.qrc
  deskflow-gui.cpp
)

target_link_libraries(
  ${target}
  gui
  common
  Qt6::Core
  Qt6::Widgets
  Qt6::Network)

if(WIN32)
  set_target_properties(${target} PROPERTIES LINK_FLAGS "/NODEFAULTLIB:LIBCMT")
  install(
    TARGETS ${target}
    RUNTIME_DEPENDENCY_SET guiDeps
    DESTINATION .
  )
  install(RUNTIME_DEPENDENCY_SET guiDeps
    PRE_EXCLUDE_REGEXES
      "api-ms-win-.*"
      "ext-ms-.*"
      "^hvsifiletrust\\.dll$"
    POST_EXCLUDE_REGEXES
      ".*system32.*"
    RUNTIME DESTINATION .
  )

  add_custom_command(
    TARGET ${target} POST_BUILD
      COMMAND ${DEPLOYQT} --no-compiler-runtime --no-system-d3d-compiler --no-quick-import -network $<TARGET_FILE:${target}>
  )
elseif(APPLE)
  set_target_properties(${target} PROPERTIES
    INSTALL_RPATH "@loader_path/../Libraries;@loader_path/../Frameworks"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/deskflow.plist"
  )
  install(TARGETS ${target} BUNDLE DESTINATION .)
else()
  install(TARGETS ${target} DESTINATION bin)
  generate_app_man(${target})
endif()
