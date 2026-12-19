add_library(ccp_backend STATIC
  FakeBackend.cpp
  HidDescriptor.cpp
  HidrawDiscovery.cpp
  HidrawBackend.cpp
  HidrawExchange.cpp
  HidrawTransactions.cpp)
target_include_directories(ccp_backend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(ccp_backend PUBLIC ccp_core)
