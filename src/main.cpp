#include "native_agent_runtime/version.hpp"

#include <iostream>

int main() {
    std::cout << "native-agent-runtime " << nar::version_string() << '\n';
    return 0;
}
