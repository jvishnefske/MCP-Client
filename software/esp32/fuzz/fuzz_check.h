#ifndef FUZZ_CHECK_H
#define FUZZ_CHECK_H

#include <cstdlib>
#include <iostream>
#include <source_location>

// Oracle failure: report where and abort so libFuzzer records the input.
inline void fuzz_check(bool ok, std::source_location where = std::source_location::current()) {
  if (!ok) {
    std::cerr << where.file_name() << ':' << where.line() << ": check failed in " << where.function_name()
              << '\n';
    std::abort();
  }
}

#endif
