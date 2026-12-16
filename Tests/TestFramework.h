#pragma once
// Minimal dependency-free test harness.
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace test {
struct Case { const char* name; std::function<void()> fn; };
inline std::vector<Case>& registry() { static std::vector<Case> r; return r; }
inline int& failures() { static int f = 0; return f; }
struct Register { Register(const char* n, std::function<void()> f) { registry().push_back({n, f}); } };
} // namespace test

#define TEST_CASE(name)                                                   \
  static void name();                                                     \
  static test::Register reg_##name(#name, name);                          \
  static void name()

#define CHECK(cond)                                                                   \
  do {                                                                                \
    if (!(cond)) {                                                                    \
      std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);               \
      ++test::failures();                                                             \
    }                                                                                 \
  } while (0)

#define CHECK_MSG(cond, msg)                                                          \
  do {                                                                                \
    if (!(cond)) {                                                                    \
      std::printf("    FAILED %s:%d: %s (%s)\n", __FILE__, __LINE__, #cond,            \
                  std::string(msg).c_str());                                          \
      ++test::failures();                                                             \
    }                                                                                 \
  } while (0)
