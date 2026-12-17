find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2)
qt_standard_project_setup(REQUIRES 6.5)

# Qt side logic without any QML, so tests can link it.
add_library(ccp_appcore STATIC KeyboardController.cpp)
target_include_directories(ccp_appcore PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(ccp_appcore PUBLIC ccp_backend Qt6::Core Qt6::Gui)

qt_add_executable(colorcherrypick main.cpp)

qt_add_qml_module(colorcherrypick
  URI ColorCherryPick
  VERSION 1.0
  QML_FILES Main.qml ColorPicker.qml KeyboardPreview.qml
)

target_link_libraries(colorcherrypick PRIVATE
  ccp_appcore Qt6::Quick Qt6::QuickControls2)

if(CCP_BUILD_TESTS)
  # Headless: loads the whole UI against the fake backend and exits.
  add_test(NAME app_smoke
    COMMAND colorcherrypick --fake-backend --smoke-test)
  set_tests_properties(app_smoke PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 30)
endif()
