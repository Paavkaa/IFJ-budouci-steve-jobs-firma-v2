// Wiring smoke test — replace/extend once real modules exist under src/.
// Pattern for testing a C module from here:
//   extern "C" { #include "../src/<module>.h" }
//   TEST(ModuleName, Behavior) { EXPECT_EQ(fn(x), y); }
#include <gtest/gtest.h>

TEST(Smoke, GoogleTestIsWired)
{
    EXPECT_EQ(1 + 1, 2);
}
