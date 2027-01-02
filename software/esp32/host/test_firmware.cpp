// Host tests of the MCP client firmware (src/ and lib/) against the ESP-IDF stand-ins in fake_idf/.
#include <iostream>

#include "check.h"

int main() {
  Checker t;
  RunFakeIdfTests(t);
  RunMfrc522Tests(t);
  RunGeneralUtilsTests(t);
  RunConfigTests(t);
  RunApiTests(t);
  RunAppTests(t);
  if (t.failures() != 0) {
    std::cout << t.failures() << " of " << t.checks() << " check(s) failed\n";
    return 1;
  }
  std::cout << "all " << t.checks() << " firmware checks passed\n";
  return 0;
}
