#include "config/config_service.h"
#include "i18n/i18n_service.h"
#include "net/http_client.h"
#include "system/location_service.h"
#include "test_isolation.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unistd.h>

namespace {

  void writeConfig(const std::filesystem::path& path, std::string_view locationConfig) {
    std::ofstream file(path);
    file << "[location]\n" << locationConfig;
  }

} // namespace

int main() {
  return nythera::test::runTest([] {
    const nythera::test::ScopedTestEnv env({.prefix = "nythera-location"});
    const auto configDir = env.config() / "nythera";
    std::filesystem::create_directories(configDir);

    const auto configPath = configDir / "config.toml";
    writeConfig(configPath, "auto_locate = false\naddress = \"\"\nlatitude = 52.52\nlongitude = 13.405\n");
    i18n::Service::instance().init("en");

    {
      ConfigService config;
      HttpClient http;
      http.setOfflineMode(true);
      LocationService location(config, http);
      location.initialize();

      auto resolved = location.resolvedLocation();
      TEST_CHECK(resolved.has_value());
      TEST_NEAR(resolved->latitude, 52.52, 1e-9);
      TEST_NEAR(resolved->longitude, 13.405, 1e-9);
      TEST_CHECK(resolved->sourceLabel == "Manual");
      TEST_CHECK(!location.resolving());

      int changes = 0;
      location.addChangeCallback([&changes] { ++changes; });

      writeConfig(configPath, "auto_locate = false\naddress = \"\"\nlatitude = 40.7128\nlongitude = -74.006\n");
      config.forceReload();
      resolved = location.resolvedLocation();
      TEST_CHECK(changes == 1);
      TEST_CHECK(resolved.has_value());
      TEST_NEAR(resolved->latitude, 40.7128, 1e-9);
      TEST_NEAR(resolved->longitude, -74.006, 1e-9);

      writeConfig(configPath, "auto_locate = false\naddress = \"\"\nlatitude = 40.7128\n");
      config.forceReload();
      TEST_CHECK(changes == 2);
      TEST_CHECK(!location.resolvedLocation().has_value());

      writeConfig(configPath, "auto_locate = true\naddress = \"\"\nlatitude = 51.5072\nlongitude = -0.1276\n");
      config.forceReload();
      TEST_CHECK(changes == 3);
      TEST_CHECK(location.resolving());
      TEST_CHECK(!location.resolvedLocation().has_value());

      writeConfig(configPath, "auto_locate = false\naddress = \"\"\nlatitude = 51.5072\nlongitude = -0.1276\n");
      config.forceReload();
      resolved = location.resolvedLocation();
      TEST_CHECK(changes == 4);
      TEST_CHECK(resolved.has_value());
      TEST_NEAR(resolved->latitude, 51.5072, 1e-9);
      TEST_NEAR(resolved->longitude, -0.1276, 1e-9);
    }
  });
}
