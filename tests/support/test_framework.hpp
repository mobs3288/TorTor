#pragma once

// Tests are written with the GoogleTest vocabulary. They can be built with
// real GoogleTest (-DTORTOR_USE_GTEST=ON) or with this dependency-free harness
// so M1 is runnable even before package dependencies are installed.
#if defined(TORTOR_USE_GTEST)
#include <gtest/gtest.h>
#else
#include <iostream>
#include <vector>

namespace tortor::test {

struct TestCase {
    const char* suite;
    const char* name;
    void (*body)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

struct Registrar {
    Registrar(const char* suite, const char* name, void (*body)()) {
        registry().push_back({suite, name, body});
    }
};

inline int& currentFailures() {
    static int failures = 0;
    return failures;
}

inline int runAll() {
    int failedTests = 0;
    for (const auto& testCase : registry()) {
        currentFailures() = 0;
        try {
            testCase.body();
        } catch (...) {
            ++currentFailures();
        }
        if (currentFailures() == 0) {
            std::cout << "[  OK  ] " << testCase.suite << "." << testCase.name << '\n';
        } else {
            ++failedTests;
            std::cout << "[ FAIL ] " << testCase.suite << "." << testCase.name
                      << " (" << currentFailures() << " failed checks)\n";
        }
    }
    std::cout << "Tests: " << registry().size() << " | passed: "
              << registry().size() - static_cast<std::size_t>(failedTests)
              << " | failed: " << failedTests << '\n';
    return failedTests;
}

} // namespace tortor::test

#define TORTOR_JOIN_IMPL(a, b) a##b
#define TORTOR_JOIN(a, b) TORTOR_JOIN_IMPL(a, b)

#define TEST(suite, name)                                                        \
    static void TORTOR_JOIN(suite, _##name##_body)();                             \
    static ::tortor::test::Registrar TORTOR_JOIN(suite, _##name##_reg)(           \
        #suite, #name, &TORTOR_JOIN(suite, _##name##_body));                     \
    static void TORTOR_JOIN(suite, _##name##_body)()

#define TORTOR_CHECK(condition, text)                                            \
    do {                                                                         \
        if (!(condition)) {                                                      \
            ++::tortor::test::currentFailures();                                 \
            std::cout << "    " << __FILE__ << ":" << __LINE__ << ": " << text   \
                      << '\n';                                                   \
        }                                                                        \
    } while (false)

#define EXPECT_TRUE(condition) TORTOR_CHECK((condition), "expected true: " #condition)
#define EXPECT_FALSE(condition) TORTOR_CHECK(!(condition), "expected false: " #condition)
#define EXPECT_EQ(lhs, rhs) TORTOR_CHECK((lhs) == (rhs), "expected equal: " #lhs " == " #rhs)
#define EXPECT_NE(lhs, rhs) TORTOR_CHECK((lhs) != (rhs), "expected different: " #lhs " != " #rhs)

#define RUN_ALL_TESTS() ::tortor::test::runAll()
#endif
