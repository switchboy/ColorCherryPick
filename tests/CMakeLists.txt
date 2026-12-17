find_package(Qt6 REQUIRED COMPONENTS Test)
qt_standard_project_setup()

function(ccp_add_test name)
  add_executable(${name} ${name}.cpp)
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(${name} PRIVATE ccp_core ccp_backend Qt6::Test)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

ccp_add_test(tst_rgb)
ccp_add_test(tst_protocol)
ccp_add_test(tst_fake_backend)
ccp_add_test(tst_mode_info)
ccp_add_test(tst_preview)
ccp_add_test(tst_hid_discovery)
ccp_add_test(tst_hidraw_backend)
ccp_add_test(tst_hidraw_hardware)
set_tests_properties(tst_hidraw_hardware PROPERTIES LABELS hardware)

if(TARGET ccp_appcore)
  add_executable(tst_keyboard_controller tst_keyboard_controller.cpp)
  target_include_directories(tst_keyboard_controller PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_keyboard_controller PRIVATE ccp_appcore Qt6::Test)
  add_test(NAME tst_keyboard_controller COMMAND tst_keyboard_controller)

  add_executable(tst_preview_animator tst_preview_animator.cpp)
  target_include_directories(tst_preview_animator PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_preview_animator PRIVATE ccp_appcore Qt6::Test)
  add_test(NAME tst_preview_animator COMMAND tst_preview_animator)

  set_tests_properties(tst_keyboard_controller tst_preview_animator PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
