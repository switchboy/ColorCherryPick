find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Network)
qt_standard_project_setup(REQUIRES 6.5)

# Qt side logic without any QML, so tests can link it.
add_library(ccp_appcore STATIC KeyboardController.cpp EffectCatalog.cpp PreviewAnimator.cpp PerKeyEditor.cpp StateStore.cpp StartValues.cpp GradientEditor.cpp ModelFiles.cpp ConfirmedModels.cpp SingleInstance.cpp)
target_include_directories(ccp_appcore PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(ccp_appcore PUBLIC ccp_backend Qt6::Core Qt6::Gui Qt6::Network)

# The window itself (QML) as a library of its own, so that the shipped program and the test harness load the very same module.
qt_add_library(ccp_ui STATIC)
qt_add_qml_module(ccp_ui
  URI ColorCherryPick
  VERSION 1.0
  QML_FILES Main.qml ColorPicker.qml KeyboardPreview.qml GradientBar.qml
)

# Everything the program does after its command line is understood (see AppRunner.h).
add_library(ccp_apprunner STATIC AppRunner.cpp)
target_compile_definitions(ccp_apprunner PRIVATE CCP_VERSION="${PROJECT_VERSION}")
target_link_libraries(ccp_apprunner PUBLIC ccp_appcore Qt6::Quick Qt6::QuickControls2)

# The shipped program: the real keyboard and nothing else. No test flags, no fake keyboard.
qt_add_executable(colorcherrypick main.cpp)
target_link_libraries(colorcherrypick PRIVATE ccp_apprunner ccp_backend ccp_ui ccp_uiplugin)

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
