#include "system/cpu_freq.h"
#include "test_isolation.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>

namespace {

  void writeStat(const std::filesystem::path& path, const std::string& value) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out{path};
    out << value;
  }

} // namespace

int main() {
  return nythera::test::runTest([] {
    const nythera::test::ScopedTestEnv env({.prefix = "nythera-cpu-freq"});
    const auto& root = env.work();

    writeStat(root / "cpu0/cpufreq/scaling_cur_freq", "1800000");
    writeStat(root / "cpu1/cpufreq/scaling_cur_freq", "2400000");
    TEST_NEAR(nythera::system::cpu_freq::Reader(root).read().curMhz, 2100.0, 0.5); // average across cores

    writeStat(root / "cpu0/cpufreq/scaling_cur_freq", "0");
    TEST_NEAR(nythera::system::cpu_freq::Reader(root).read().curMhz, 2400.0, 0.5); // zero entries skipped

    const std::filesystem::path emptyRoot = root / "empty";
    std::filesystem::create_directory(emptyRoot);
    TEST_CHECK(!nythera::system::cpu_freq::Reader(emptyRoot).read().curMhz.has_value());

    writeStat(root / "cpufreq/", ""); // stray non-cpuN dir at root must be ignored
    std::filesystem::create_directory(root / "offline");
    TEST_NEAR(nythera::system::cpu_freq::Reader(root).read().curMhz, 2400.0, 0.5); // stray dirs ignored

    writeStat(root / "cpu0/cpufreq/scaling_max_freq", "4800000");
    TEST_NEAR(nythera::system::cpu_freq::Reader(root).read().maxMhz, 4800.0, 0.5);

    TEST_CHECK(!nythera::system::cpu_freq::Reader(emptyRoot).read().maxMhz.has_value());

    {
      // A reader keeps its files open: rewritten values are seen without a rescan, and new cores show up
      // after the periodic rescan.
      nythera::system::cpu_freq::Reader reader(root);
      TEST_NEAR(reader.read().curMhz, 2400.0, 0.5);
      writeStat(root / "cpu1/cpufreq/scaling_cur_freq", "3000000");
      TEST_NEAR(reader.read().curMhz, 3000.0, 0.5);
      writeStat(root / "cpu2/cpufreq/scaling_cur_freq", "1000000");
      bool sawNewCore = false;
      for (int i = 0; i < 100 && !sawNewCore; ++i) {
        const auto freqs = reader.read();
        sawNewCore = freqs.curMhz.has_value() && *freqs.curMhz < 2500.0;
      }
      TEST_CHECK(sawNewCore);
      std::filesystem::remove_all(root / "cpu2");
      writeStat(root / "cpu1/cpufreq/scaling_cur_freq", "2400000");
    }

    std::filesystem::remove_all(root / "cpu0/cpufreq");
    std::filesystem::remove_all(root / "cpu1/cpufreq");
    const auto unavailable = nythera::system::cpu_freq::Reader(root).read();
    TEST_CHECK(!unavailable.curMhz.has_value());
    TEST_CHECK(!unavailable.maxMhz.has_value());
  });
}
