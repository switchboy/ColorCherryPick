add_library(ccp_core STATIC Rgb.cpp Protocol.cpp ModeInfo.cpp PreviewLayout.cpp PreviewAnimation.cpp PerKeyColors.cpp KeySlots.cpp Gradient.cpp KeyTable.cpp Models.cpp Layout.cpp)
target_include_directories(ccp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
