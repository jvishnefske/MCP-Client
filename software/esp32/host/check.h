// Minimal check helper shared by the firmware host tests.
#ifndef MCP_HOST_CHECK_H
#define MCP_HOST_CHECK_H

#include <iostream>
#include <source_location>

class Checker {
public:
  void check(bool ok, std::source_location where = std::source_location::current()) {
    checks_++;
    if (!ok) {
      std::cout << where.file_name() << ':' << where.line() << ": FAILED in " << where.function_name() << '\n';
      failures_++;
    }
  }

  int failures() const { return failures_; }
  int checks() const { return checks_; }

private:
  int failures_ = 0;
  int checks_ = 0;
};

void RunMfrc522Tests(Checker& t);
void RunGeneralUtilsTests(Checker& t);
void RunConfigTests(Checker& t);
void RunApiTests(Checker& t);
void RunAppTests(Checker& t);
void RunFakeIdfTests(Checker& t);

#endif
