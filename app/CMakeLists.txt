find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Network)
qt_standard_project_setup(REQUIRES 6.5)

# Qt side logic without any QML, so tests can link it.
add_library(ccp_appcore STATIC KeyboardController.cpp EffectCatalog.cpp PreviewAnimator.cpp PerKeyEditor.cpp StateStore.cpp StartValues.cpp GradientEditor.cpp ModelFiles.cpp ConfirmedModels.cpp SingleInstance.cpp)
target_include_directories(ccp_appcore PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(ccp_appcore PUBLIC ccp_backend Qt6::Core Qt6::Gui Qt6::Network)

qt_add_executable(colorcherrypick main.cpp)

qt_add_qml_module(colorcherrypick
  URI ColorCherryPick
  VERSION 1.0
  QML_FILES Main.qml ColorPicker.qml KeyboardPreview.qml GradientBar.qml
)

target_compile_definitions(colorcherrypick PRIVATE CCP_VERSION="${PROJECT_VERSION}")
target_link_libraries(colorcherrypick PRIVATE
  ccp_appcore Qt6::Quick Qt6::QuickControls2)

if(CCP_BUILD_TESTS)
  # Headless: loads the whole UI against the fake backend and exits.
  # One launch per effect so a QML error in any mode's controls fails the build.
  # Keep the range in step with selectableModes() (tests/tst_mode_info.cpp asserts the count, 10).
  foreach(index RANGE 0 9)
    add_test(NAME app_smoke_mode_${index}
      COMMAND colorcherrypick --fake-backend --no-state --smoke-test --mode ${index})
    set_tests_properties(app_smoke_mode_${index} PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
      TIMEOUT 30)
  endforeach()
  add_test(NAME app_smoke_gradient
    COMMAND colorcherrypick --fake-backend --no-state --smoke-test --gradient)
  set_tests_properties(app_smoke_gradient PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 30)
  add_test(NAME app_smoke_per_key
    COMMAND colorcherrypick --fake-backend --no-state --smoke-test --per-key)
  set_tests_properties(app_smoke_per_key PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 30)
endif()

include(GNUInstallDirs)
install(TARGETS colorcherrypick RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${PROJECT_SOURCE_DIR}/packaging/colorcherrypick.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/colorcherrypick.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# udev scans <prefix>/lib/udev/rules.d for /usr and /usr/local alike.
install(FILES ${PROJECT_SOURCE_DIR}/packaging/udev/70-cherry-rgb.rules
        DESTINATION lib/udev/rules.d)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/colorcherrypick)
