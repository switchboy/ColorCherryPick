find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(colorcherrypick main.cpp)

qt_add_qml_module(colorcherrypick
  URI ColorCherryPick
  VERSION 1.0
  QML_FILES Main.qml
)

target_link_libraries(colorcherrypick PRIVATE
  ccp_core Qt6::Quick Qt6::QuickControls2)
