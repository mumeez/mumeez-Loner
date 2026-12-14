#include "test_framework.h"

#include <iostream>

int main() {
    int passed = 0;
    int failed = 0;
    for (const auto& tc : testfw::registry()) {
        try {
            tc.fn();
            std::cout << "[PASS] " << tc.name << "\n";
            ++passed;
        } catch (const testfw::Failure& f) {
            std::cerr << "[FAIL] " << tc.name << ": " << f.message << "\n";
            ++failed;
        } catch (const std::exception& e) {
            std::cerr << "[FAIL] " << tc.name << ": exception: " << e.what() << "\n";
            ++failed;
        }
    }
    std::cout << "\nTotal: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
