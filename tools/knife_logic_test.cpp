// Standalone check of the throwing-knife rules (no engine, no window):
//   g++ -std=c++17 -I../src knife_logic_test.cpp -o knife_logic_test && ./knife_logic_test
#include "../src/knife_rules_check.h"
int main() {
    int total = 0;
    const int failed = knifeRuleChecks([&](bool ok, const char* name) { total++; std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); });
    std::printf("%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
