#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace testfw {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) {
        registry().push_back({name, std::move(fn)});
    }
};

struct Failure {
    std::string message;
};

#define TEST_CASE(name)                                                       \
    static void test_fn_##name();                                             \
    static ::testfw::Registrar test_reg_##name(#name, test_fn_##name);        \
    static void test_fn_##name()

#define CHECK(expr)                                                           \
    do {                                                                      \
        if (!(expr)) {                                                        \
            std::ostringstream oss;                                           \
            oss << __FILE__ << ":" << __LINE__ << ": CHECK failed: " << #expr;\
            throw ::testfw::Failure{oss.str()};                               \
        }                                                                     \
    } while (0)

#define CHECK_EQ(a, b)                                                        \
    do {                                                                      \
        auto _va = (a);                                                       \
        auto _vb = (b);                                                       \
        if (!(_va == _vb)) {                                                  \
            std::ostringstream oss;                                           \
            oss << __FILE__ << ":" << __LINE__ << ": CHECK_EQ failed: "       \
                << #a << " != " << #b;                                        \
            throw ::testfw::Failure{oss.str()};                               \
        }                                                                     \
    } while (0)

}  // namespace testfw
