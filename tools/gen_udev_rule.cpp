// Prints the udev rule generated from the model table (core/Models.cpp) to stdout.
#include <iostream>

#include "core/Models.h"

int main() {
    std::cout << ccp::generateUdevRule();
    return 0;
}
