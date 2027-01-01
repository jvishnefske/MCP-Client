# Fuzz targets

libFuzzer targets for `lib/mcp_client/mcp_protocol`, built on a host with
ASan and UBSan against cJSON 1.7.15, the version ESP-IDF v4.4.5 ships
(`host/CMakeLists.txt`, `-DMCP_FUZZ=ON`).

| Target | Input | Oracles |
| --- | --- | --- |
| `fuzz_verify_response` | HTTP body of the verify endpoint (exact-size buffer) | no over-read; access granted only when `authorized` is `"true"` or `true` |
| `fuzz_urls` | server URL, client id, NFC id, buffer size | built URLs fit the buffer, equal the expected string and contain only validated parts |
| `fuzz_uid_format` | UID bytes, buffer size | hex output decodes back to the UID and stays in the buffer |

```sh
CC=clang CXX=clang++ cmake -S host -B build-fuzz -DMCP_FUZZ=ON && cmake --build build-fuzz
mkdir -p work && ./build-fuzz/fuzz_verify_response work fuzz/corpus/fuzz_verify_response \
  -dict=fuzz/verify_response.dict -max_total_time=60
```

Without `-DMCP_FUZZ=ON` (any compiler), each target is linked with `replay_main.cpp`
instead of libFuzzer and `ctest` replays its seed corpus (`fuzz_<target>_seeds`), so the
seeds and oracles are checked on every host build and measured by the coverage job.

CI (`.github/workflows/fuzz.yml`) runs each target for 60 s on pull requests
and pushes, 600 s daily, and on demand, keeping the corpus in the Actions
cache. A crash is a bug: fix the code and add the input as a regression test
in `host/test_protocol.cpp` (as for `corpus/fuzz_verify_response/regression_trailing_comma`).
