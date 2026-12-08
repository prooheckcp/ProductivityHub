// Prints how many golden comparisons each area made. doctest runs test cases
// ordered by file name, so this file (zz_) runs after the other golden tests;
// run with -s to see the messages.
#include "golden_util.hpp"

TEST_CASE("golden: coverage summary") {
  int total = 0;
  int failed = 0;
  for (const auto& [area, c] : golden::counters()) {
    MESSAGE(area << ": " << c.compared << " compared, " << c.failed << " failed");
    total += c.compared;
    failed += c.failed;
  }
  MESSAGE("golden total: " << total << " comparisons, " << failed << " failed");
  CHECK(failed == 0);
}
