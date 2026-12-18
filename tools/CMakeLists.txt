add_executable(ccp-gen-udev-rule gen_udev_rule.cpp)
target_include_directories(ccp-gen-udev-rule PRIVATE ${PROJECT_SOURCE_DIR})
target_link_libraries(ccp-gen-udev-rule PRIVATE ccp_appcore)
