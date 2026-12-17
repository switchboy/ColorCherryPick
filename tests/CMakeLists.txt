find_package(Qt6 REQUIRED COMPONENTS Test)
qt_standard_project_setup()

function(ccp_add_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ccp_core Qt6::Test)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

ccp_add_test(tst_rgb)
ccp_add_test(tst_protocol)
