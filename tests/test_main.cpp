#include "test_framework.h"

int main() {
    int passed = 0;
    int failed = 0;

    for (const auto& testCase : testfw::cases()) {
        const int before = testfw::failures();
        testCase.fn();
        if (testfw::failures() == before) {
            ++passed;
            std::cout << "[ OK ] " << testCase.name << "\n";
        } else {
            ++failed;
            std::cout << "[FAIL] " << testCase.name << "\n";
        }
    }

    std::cout << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
