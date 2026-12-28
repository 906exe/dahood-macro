#pragma once
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace testfw {

struct Case {
    const char* name;
    void (*fn)();
};

inline std::vector<Case>& cases() {
    static std::vector<Case> all;
    return all;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Reg {
    Reg(const char* name, void (*fn)()) { cases().push_back({name, fn}); }
};

inline void fail(const char* file, int line, const std::string& message) {
    ++failures();
    std::cerr << "    FAIL " << file << ":" << line << ": " << message << "\n";
}

} // namespace testfw

#define TEST(name)                                      \
    static void name();                                 \
    static ::testfw::Reg reg_##name(#name, &name);      \
    static void name()

#define CHECK(expr)                                                          \
    do {                                                                     \
        if (!(expr))                                                         \
            ::testfw::fail(__FILE__, __LINE__, #expr);                       \
    } while (0)

#define CHECK_EQ(a, b)                                                       \
    do {                                                                     \
        const auto& _a = (a);                                                \
        const auto& _b = (b);                                                \
        if (!(_a == _b)) {                                                   \
            std::ostringstream _os;                                          \
            _os << #a << " == " << #b << " (got " << _a << " vs " << _b << ")"; \
            ::testfw::fail(__FILE__, __LINE__, _os.str());                   \
        }                                                                    \
    } while (0)
