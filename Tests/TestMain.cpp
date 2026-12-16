#include "TestFramework.h"

#include <chrono>
#include <cstring>

int main(int argc, char** argv) {
  int failedCases = 0, run = 0;
  for (auto& c : test::registry()) {
    if (argc > 1 && std::strstr(c.name, argv[1]) == nullptr) continue;
    const int before = test::failures();
    const auto t0 = std::chrono::steady_clock::now();
    c.fn();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const bool ok = test::failures() == before;
    std::printf("%s %-48s %7.0f ms\n", ok ? "[ OK ]" : "[FAIL]", c.name, ms);
    failedCases += !ok;
    ++run;
  }
  std::printf("\n%d/%d test cases passed\n", run - failedCases, run);
  return failedCases ? 1 : 0;
}
