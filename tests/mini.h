#pragma once
// Winziges Test-Geruest: TEST(name) { CHECK(...); }  ->  main() ruft alle auf.
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

struct MiniCase {
    const char* name;
    std::function<void()> fn;
};
inline std::vector<MiniCase>& miniRegistry() {
    static std::vector<MiniCase> r;
    return r;
}
inline int g_failures = 0, g_checks = 0;
struct MiniRegistrar {
    MiniRegistrar(const char* n, std::function<void()> f) { miniRegistry().push_back({n, std::move(f)}); }
};
#define TEST(name)                                         \
    static void test_##name();                             \
    static MiniRegistrar reg_##name(#name, test_##name);   \
    static void test_##name()
#define CHECK(cond)                                                                      \
    do {                                                                                 \
        ++g_checks;                                                                      \
        if (!(cond)) {                                                                   \
            ++g_failures;                                                                \
            std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);              \
        }                                                                                \
    } while (0)
#define CHECK_NEAR(a, b, eps)                                                                                        \
    do {                                                                                                             \
        ++g_checks;                                                                                                  \
        const double va = static_cast<double>(a), vb = static_cast<double>(b);                                       \
        if (!(std::fabs(va - vb) <= static_cast<double>(eps))) {                                                     \
            ++g_failures;                                                                                            \
            std::printf("    FAIL %s:%d: %s ~ %s  (%g vs %g)\n", __FILE__, __LINE__, #a, #b, va, vb);                \
        }                                                                                                            \
    } while (0)
inline int miniMain() {
    int failedTests = 0;
    for (const MiniCase& t : miniRegistry()) {
        const int before = g_failures;
        std::printf("[ RUN  ] %s\n", t.name);
        std::fflush(stdout);
        t.fn();
        const bool failed = g_failures != before;
        failedTests += failed;
        std::printf("[ %s ] %s\n", failed ? "FAIL" : " OK ", t.name);
    }
    std::printf("\n%zu Tests, %d Pruefungen, %d Fehler\n", miniRegistry().size(), g_checks, g_failures);
    return failedTests == 0 ? 0 : 1;
}
