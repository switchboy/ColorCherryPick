find_package(Qt6 REQUIRED COMPONENTS Test Qml Quick QuickControls2)
qt_standard_project_setup()

# Test-only code shared by the tests and the UI harness: the in-memory fake keyboard.
add_library(ccp_testsupport STATIC support/FakeBackend.cpp)
target_include_directories(ccp_testsupport PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(ccp_testsupport PUBLIC ccp_backend)

function(ccp_add_test name)
  add_executable(${name} ${name}.cpp)
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(${name} PRIVATE ccp_core ccp_backend ccp_testsupport Qt6::Test)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

ccp_add_test(tst_rgb)
ccp_add_test(tst_protocol)
ccp_add_test(tst_fake_backend)
ccp_add_test(tst_mode_info)
ccp_add_test(tst_preview)
ccp_add_test(tst_per_key)
ccp_add_test(tst_layout)
ccp_add_test(tst_usb_info)
ccp_add_test(tst_models)
target_compile_definitions(tst_models PRIVATE CCP_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
ccp_add_test(tst_key_table)
ccp_add_test(tst_gradient)
ccp_add_test(tst_key_slots)
ccp_add_test(tst_hid_discovery)
ccp_add_test(tst_hidraw_backend)
ccp_add_test(tst_hidraw_hardware)
set_tests_properties(tst_hidraw_hardware PROPERTIES LABELS hardware)

if(TARGET ccp_appcore)
  add_executable(tst_keyboard_controller tst_keyboard_controller.cpp)
  target_include_directories(tst_keyboard_controller PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_keyboard_controller PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  target_compile_definitions(tst_keyboard_controller PRIVATE CCP_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  add_test(NAME tst_keyboard_controller COMMAND tst_keyboard_controller)

  add_executable(tst_state_store tst_state_store.cpp)
  target_include_directories(tst_state_store PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_state_store PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_state_store COMMAND tst_state_store)

  add_executable(tst_model_files tst_model_files.cpp)
  target_include_directories(tst_model_files PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_model_files PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_model_files COMMAND tst_model_files)

  add_executable(tst_confirmed_models tst_confirmed_models.cpp)
  target_include_directories(tst_confirmed_models PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_confirmed_models PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_confirmed_models COMMAND tst_confirmed_models)

  add_executable(tst_single_instance tst_single_instance.cpp)
  target_include_directories(tst_single_instance PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_single_instance PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_single_instance COMMAND tst_single_instance)
  set_tests_properties(tst_single_instance PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  add_executable(tst_start_values tst_start_values.cpp)
  target_include_directories(tst_start_values PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_start_values PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_start_values COMMAND tst_start_values)

  add_executable(tst_gradient_editor tst_gradient_editor.cpp)
  target_include_directories(tst_gradient_editor PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_gradient_editor PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_gradient_editor COMMAND tst_gradient_editor)

  add_executable(tst_per_key_editor tst_per_key_editor.cpp)
  target_include_directories(tst_per_key_editor PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_per_key_editor PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_per_key_editor COMMAND tst_per_key_editor)

  # Loads the real Main.qml from the source tree and drives it headlessly.
  add_executable(tst_ui_colours tst_ui_colours.cpp)
  target_include_directories(tst_ui_colours PRIVATE ${PROJECT_SOURCE_DIR})
  target_compile_definitions(tst_ui_colours PRIVATE CCP_APP_DIR="${PROJECT_SOURCE_DIR}/app")
  target_link_libraries(tst_ui_colours PRIVATE ccp_appcore ccp_testsupport Qt6::Test Qt6::Qml Qt6::Quick Qt6::QuickControls2)
  add_test(NAME tst_ui_colours COMMAND tst_ui_colours)

  add_executable(tst_preview_animator tst_preview_animator.cpp)
  target_include_directories(tst_preview_animator PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(tst_preview_animator PRIVATE ccp_appcore ccp_testsupport Qt6::Test)
  add_test(NAME tst_preview_animator COMMAND tst_preview_animator)

  set_tests_properties(tst_keyboard_controller tst_preview_animator tst_per_key_editor tst_ui_colours tst_state_store tst_start_values tst_gradient_editor PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()

# Guards the udev rule's scope (code review): the models of the table, one interface, hidraw only, no raw USB.
set(CCP_UDEV_RULE ${PROJECT_SOURCE_DIR}/packaging/udev/70-cherry-rgb.rules)
add_test(NAME udev_rule_scope COMMAND sh -c "\
  rule=\"${CCP_UDEV_RULE}\"; \
  ! grep -v '^ *#' \"$rule\" | grep -q 'SUBSYSTEM==\"usb\"' || { echo 'rule grants raw USB access'; exit 1; }; \
  grep -v '^ *#' \"$rule\" | grep -Eq 'ENV\\{ID_MODEL_ID\\}==\"([0-9a-f]{4}[|])*00c4([|][0-9a-f]{4})*\"' || { echo 'rule must list the 00c4 and only 4 digit product ids'; exit 1; }; \
  ! grep -v '^ *#' \"$rule\" | grep -Eq '00b8|00e0|00e1|00e2|01a4' || { echo 'rule lists a legacy, service-mode or mouse id'; exit 1; }; \
  grep -v '^ *#' \"$rule\" | grep -q 'ENV{ID_USB_INTERFACE_NUM}==\"01\"' || { echo 'rule is not limited to interface 1'; exit 1; }; \
  ! grep -v '^ *#' \"$rule\" | grep -q 'ATTRS{' || { echo 'ATTRS keys must match one parent, use ENV{ID_*} instead'; exit 1; }")
find_program(CCP_UDEVADM udevadm)
if(CCP_UDEVADM)
  add_test(NAME udev_rule_syntax COMMAND ${CCP_UDEVADM} verify ${CCP_UDEV_RULE})
endif()

if(TARGET ccp_apprunner)
  # The UI test harness: the same window as the shipped program, with the fake keyboard and the test and screenshot options.
  # Not installed.
  qt_add_executable(ccp-ui-harness harness/ui_harness_main.cpp)
  target_link_libraries(ccp-ui-harness PRIVATE ccp_apprunner ccp_testsupport ccp_ui ccp_uiplugin)

  # Headless: loads the whole UI against the fake backend and exits.
  # One launch per effect so a QML error in any mode's controls fails the build.
  # Keep the range in step with selectableModes() (tests/tst_mode_info.cpp asserts the count, 10).
  foreach(index RANGE 0 9)
    add_test(NAME app_smoke_mode_${index}
      COMMAND ccp-ui-harness --fake-backend --no-state --smoke-test --mode ${index})
    set_tests_properties(app_smoke_mode_${index} PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
      TIMEOUT 30)
  endforeach()
  add_test(NAME app_smoke_gradient
    COMMAND ccp-ui-harness --fake-backend --no-state --smoke-test --gradient)
  set_tests_properties(app_smoke_gradient PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 30)
  add_test(NAME app_smoke_per_key
    COMMAND ccp-ui-harness --fake-backend --no-state --smoke-test --per-key)
  set_tests_properties(app_smoke_per_key PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 30)
  add_test(NAME app_smoke_about
    COMMAND ccp-ui-harness --fake-backend --no-state --smoke-test --open-about)
  set_tests_properties(app_smoke_about PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 30)
  # The shipped program takes no test flags: asking for one is an error, not something it ignores.
  add_test(NAME app_has_no_test_flags COMMAND colorcherrypick --fake-backend)
  set_tests_properties(app_has_no_test_flags PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    WILL_FAIL TRUE
    TIMEOUT 30)
endif()
