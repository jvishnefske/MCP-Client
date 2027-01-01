// Replays fuzz inputs through a libFuzzer target without libFuzzer: every file named on the command
// line, or found directly in a directory named there, is read and passed to LLVMFuzzerTestOneInput.
// The host tests (host/CMakeLists.txt) run each target over its seed corpus this way, so the seeds
// and the targets' oracles are checked on every build, with gcc and gcov too.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

namespace {

bool replay_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::cerr << "cannot read " << path << '\n';
    return false;
  }
  const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  // An empty vector's data() may be null; libFuzzer always passes a valid pointer.
  const uint8_t empty = 0;
  const auto* data = bytes.empty() ? &empty : reinterpret_cast<const uint8_t*>(bytes.data());
  LLVMFuzzerTestOneInput(data, bytes.size());
  return true;
}

// Replays path, or every regular file directly in it if it is a directory; returns the number replayed.
size_t replay_path(const std::filesystem::path& path, bool& ok) {
  if (!std::filesystem::is_directory(path)) {
    ok = replay_file(path) && ok;
    return 1;
  }
  size_t replayed = 0;
  for (const auto& entry : std::filesystem::directory_iterator(path)) {
    if (entry.is_regular_file()) {
      ok = replay_file(entry.path()) && ok;
      ++replayed;
    }
  }
  return replayed;
}

}  // namespace

int main(int argc, char** argv) {
  size_t replayed = 0;
  bool ok = true;
  for (std::string_view arg : std::vector<std::string_view>(argv + 1, argv + argc)) {
    replayed += replay_path(std::filesystem::path(arg), ok);
  }
  std::cout << "replayed " << replayed << " input(s)\n";
  return ok && replayed > 0 ? 0 : 1;
}
