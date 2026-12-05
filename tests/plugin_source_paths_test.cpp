#include "config/config_types.h"
#include "scripting/plugin_source_paths.h"
#include "tests/test_check.h"

#include <cstdlib>
#include <filesystem>
#include <string>

int main() {
  ::setenv("NYTHERA_STATE_HOME", "/tmp/nythera-path-test-state", 1);
  ::setenv("NYTHERA_DATA_HOME", "/tmp/nythera-path-test-data", 1);

  const PluginSourceConfig gitSource{
      .kind = PluginSourceKind::Git,
      .name = "official",
      .location = "https://example.invalid/plugins.git",
  };
  const PluginSourceConfig pathSource{
      .kind = PluginSourceKind::Path,
      .name = "dev",
      .location = "~/dev/nythera-plugins",
  };

  const std::filesystem::path stateRoot = "/tmp/nythera-path-test-state/nythera/shell";
  TEST_CHECK(
      scripting::plugin_paths::localSourceRoot()
      == std::filesystem::path("/tmp/nythera-path-test-data/nythera/shell/plugins")
  );
  TEST_CHECK(scripting::plugin_paths::pluginSourcesDir() == (stateRoot / "plugins/sources").string());
  TEST_CHECK(scripting::plugin_paths::pluginMaterializedDir() == (stateRoot / "plugins/materialized").string());
  TEST_CHECK(
      scripting::plugin_paths::pluginDataDir("author/plugin") == (stateRoot / "plugins/data/author/plugin").string()
  );
  TEST_CHECK(scripting::plugin_paths::sourceStorageRoot(gitSource) == stateRoot / "plugins/sources/official");
  TEST_CHECK(scripting::plugin_paths::gitRepoRoot(gitSource) == stateRoot / "plugins/sources/official/repo");
  TEST_CHECK(scripting::plugin_paths::gitMaterializedRoot(gitSource) == stateRoot / "plugins/materialized/official");
  TEST_CHECK(scripting::plugin_paths::registryRoot(gitSource) == stateRoot / "plugins/materialized/official");
  TEST_CHECK(isDefaultPluginSourceName("official"));
  TEST_CHECK(isDefaultPluginSourceName("community"));
  TEST_CHECK(!isDefaultPluginSourceName("dev"));
  // Path source registry root expands the user path
  TEST_CHECK(scripting::plugin_paths::registryRoot(pathSource).string().ends_with("/dev/nythera-plugins"));
  TEST_CHECK(scripting::plugin_paths::pathIsInside("/tmp/nythera/a/b", "/tmp/nythera"));
  // Parent path must not count as inside itself
  TEST_CHECK(!scripting::plugin_paths::pathIsInside("/tmp/nythera", "/tmp/nythera"));
  // Sibling prefix must not count as inside parent
  TEST_CHECK(!scripting::plugin_paths::pathIsInside("/tmp/nythera-other/a", "/tmp/nythera"));

  return 0;
}
