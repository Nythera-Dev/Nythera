// Locks the atomic set-and-clear contract of ConfigService::mutateOverrides. Switching a calendar
// account to another provider writes the new keys and retires the ones the new provider does not own.
// Doing that as a clear followed by a set publishes an intermediate account that is neither shape and
// fails schema validation, so the mutation must reach the config exactly once.

#include "config/config_merge.h"
#include "config/config_migrations.h"
#include "config/config_service.h"
#include "config/config_types.h"
#include "shell/config/config_validation_hooks.h"
#include "shell/tray/tray_settings.h"
#include "test_isolation.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <print>
#include <string>
#include <utility>
#include <vector>

namespace {
  int g_failures = 0;

  void expect(bool condition, const char* message) {
    if (!condition) {
      std::println(stderr, "config_override_mutation: FAIL: {}", message);
      ++g_failures;
    }
  }

  void writeFile(const std::filesystem::path& path, std::string_view content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::trunc);
    out << content;
  }

  std::string readFile(const std::filesystem::path& path) {
    std::ifstream input(path);
    TEST_CHECK(input.is_open());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  }

  const CalendarConfig::Account* findAccount(const Config& config, std::string_view id) {
    const auto it = std::ranges::find(config.calendar.accounts, id, &CalendarConfig::Account::id);
    return it == config.calendar.accounts.end() ? nullptr : &*it;
  }

  const DockMonitorOverride* findDockMonitorOverride(const Config& config, std::string_view tableName) {
    const auto it = std::ranges::find(config.dock.monitorOverrides, tableName, &DockMonitorOverride::tableName);
    return it == config.dock.monitorOverrides.end() ? nullptr : &*it;
  }

  void checkSystemDefaultsAndLegacyAvatar() {
    const nythera::test::ScopedTestEnv env({.prefix = "nythera-system-defaults"});
    const auto& root = env.root();
    const auto strongDir = root / "strong";
    const auto weakDir = root / "weak";
    const std::string dirs = strongDir.string() + ":relative:" + weakDir.string() + ":" + strongDir.string();
    const nythera::test::ScopedEnvVar systemDirs("XDG_CONFIG_DIRS", dirs);
    const auto strongConfig = strongDir / "nythera" / "shell" / "config.toml";
    const auto weakConfig = weakDir / "nythera" / "shell" / "config.toml";
    const auto userConfig = env.config() / "nythera" / "shell" / "config.toml";
    constexpr std::string_view strong = "[accessibility]\nui_scale = 1.25\n";
    constexpr std::string_view weak = "[accessibility]\nui_scale = 1.5\n";
    writeFile(strongConfig, strong);
    writeFile(weakConfig, weak);
    writeFile(userConfig, "[shell]\ncircular_avatar = true\n[control_center]\ncircular_avatar = false\n");

    ConfigService config{nythera::config::shell::validator(), nythera::config::shell::overrideEffectivenessChecker()};
    TEST_CHECK(config.config().shell.circularAvatar);
    TEST_CHECK(!config.config().controlCenter.circularAvatar);
    TEST_CHECK(config.config().accessibility.uiScale == 1.25F);
    const auto generic = nythera::config::mergeConfigWithSources(userConfig.parent_path().string());
    TEST_CHECK(!generic.config.merged["accessibility"]["ui_scale"]);
    const std::vector<std::string> path{"accessibility", "ui_scale"};
    TEST_CHECK(config.setOverride(path, 1.75));
    TEST_CHECK(config.config().accessibility.uiScale == 1.75F);
    TEST_CHECK(config.clearOverride(path));
    TEST_CHECK(config.config().accessibility.uiScale == 1.25F);
    TEST_CHECK(readFile(strongConfig) == strong);
    TEST_CHECK(readFile(weakConfig) == weak);
  }

} // namespace

int main() {
  nythera::test::ScopedTestEnv env({.prefix = "nythera-override-mutation"});
  const auto& root = env.root();
  writeFile(root / "config" / "nythera" / "shell" / "config.toml", "[dock]\nenabled = true\nmonitors = [\"legacy\"]\n");

  const std::vector<std::string> typePath{"calendar", "account", "feed", "type"};
  const std::vector<std::string> serverUrlPath{"calendar", "account", "feed", "server_url"};
  const std::vector<std::string> vdirPath{"calendar", "account", "feed", "path"};

  {
    ConfigService config{nythera::config::shell::validator(), nythera::config::shell::overrideEffectivenessChecker()};

    const DockMonitorOverride* legacyDockOverride = findDockMonitorOverride(config.config(), "legacy");
    // legacy dock monitor allow-list is loaded as an override
    TEST_CHECK(legacyDockOverride != nullptr);
    // legacy dock monitor override remains owned by the hand-written config
    TEST_CHECK(!config.isOverrideOnlyDockMonitorOverride("legacy"));

    std::vector<std::pair<std::vector<std::string>, ConfigOverrideValue>> create;
    create.emplace_back(std::vector<std::string>{"calendar", "enabled"}, true);
    create.emplace_back(typePath, std::string("ics"));
    create.emplace_back(serverUrlPath, std::string("https://example.com/calendar.ics"));
    TEST_CHECK(config.setOverrides(create));
    TEST_CHECK(config.hasOverride(serverUrlPath));

    const std::vector<std::string> launcherHaze{"shell", "panel", "haze_surfaces", "launcher"};
    const std::vector<std::string> pluginHaze{"shell", "panel", "haze_surfaces", "author/plugin:panel"};
    expect(config.setOverride(launcherHaze, false), "native haze override writes");
    expect(config.setOverride(pluginHaze, true), "plugin haze override writes");
    expect(!config.config().shell.panel.hazeSurfaces.at("launcher"), "native haze override is independent");
    expect(config.config().shell.panel.hazeSurfaces.at("author/plugin:panel"), "plugin haze override is independent");
    int reloads = 0;
    config.addReloadCallback([&reloads] { ++reloads; }, "mutation-test");

    // Switch the account to a local vdir directory. `server_url` is a hard error on a vdir account and
    // `path` is required, so both edits belong to the same commit.
    std::vector<std::pair<std::vector<std::string>, ConfigOverrideValue>> switchToVdir;
    switchToVdir.emplace_back(typePath, std::string("vdir"));
    switchToVdir.emplace_back(vdirPath, std::string("/tmp/nythera-vdir-mutation-test"));
    expect(config.mutateOverrides(switchToVdir, {serverUrlPath}, nullptr), "provider switch writes");

    // provider switch reaches the config exactly once
    TEST_CHECK(reloads == 1);
    TEST_CHECK(!config.hasOverride(serverUrlPath));
    TEST_CHECK(config.hasOverride(vdirPath));
    TEST_CHECK(config.lastMutationError().empty());

    const CalendarConfig::Account* account = findAccount(config.config(), "feed");
    expect(account != nullptr, "account survives the switch");
    if (account != nullptr) {
      expect(account->type == "vdir", "account type is vdir");
      expect(account->path == "/tmp/nythera-vdir-mutation-test", "account path is set");
      expect(account->serverUrl.empty(), "account server_url is cleared");
    }

    // A mutation that changes nothing must not commit, so consumers are not woken for a no-op.
    // clearing an absent key succeeds
    TEST_CHECK(config.mutateOverrides({}, {serverUrlPath}, nullptr));
    TEST_CHECK(reloads == 1);

    TEST_CHECK(config.createDockMonitorOverride("eDP-1"));
    // created dock monitor override is GUI-owned
    TEST_CHECK(config.isOverrideOnlyDockMonitorOverride("eDP-1"));
    const DockMonitorOverride* dockOverride = findDockMonitorOverride(config.config(), "eDP-1");
    TEST_CHECK(dockOverride != nullptr);
    // created dock monitor override defaults match to its table name
    TEST_CHECK(dockOverride->match == "eDP-1");

    const std::vector<std::string> dockIconSizePath{"dock", "monitor", "eDP-1", "icon_size"};
    TEST_CHECK(config.setOverride(dockIconSizePath, std::int64_t{42}));
    TEST_CHECK(config.renameDockMonitorOverride("eDP-1", "laptop"));
    // renamed dock monitor override removes the old table
    TEST_CHECK(!config.hasOverride(dockIconSizePath));
    TEST_CHECK(config.hasOverride({"dock", "monitor", "laptop", "icon_size"}));
    dockOverride = findDockMonitorOverride(config.config(), "laptop");
    TEST_CHECK(dockOverride != nullptr && dockOverride->match == "laptop");

    TEST_CHECK(config.deleteDockMonitorOverride("laptop"));
    TEST_CHECK(findDockMonitorOverride(config.config(), "laptop") == nullptr);
  }

  const std::filesystem::path overlayRoot = root / "overlay-case";
  writeFile(overlayRoot / "config" / "nythera" / "config.toml", "[dock]\nenabled = true\n");
  writeFile(
      overlayRoot / "state" / "nythera" / "settings.toml", "config_version = 14\n[dock]\nmonitors = [\"DP-1\"]\n"
  );
  ::setenv("NYTHERA_CONFIG_HOME", (overlayRoot / "config").c_str(), 1);
  ::setenv("NYTHERA_STATE_HOME", (overlayRoot / "state").c_str(), 1);
  {
    ConfigService config{ConfigService::SettingsAccess::ReadOnly};
    const auto* migrated = findDockMonitorOverride(config.config(), "DP-1");
    expect(migrated != nullptr && migrated->enabled == true, "read-only load applies migrations in memory");
    const auto settings = toml::parse_file((overlayRoot / "state" / "nythera" / "settings.toml").string());
    expect(settings["config_version"].value_or(0) == 14, "read-only load preserves the on-disk config version");
    expect(settings["dock"]["monitors"].is_array(), "read-only load preserves the legacy override on disk");
  }
  {
    ConfigService config{nythera::config::shell::validator(), nythera::config::shell::overrideEffectivenessChecker()};
    const DockMonitorOverride* migrated = findDockMonitorOverride(config.config(), "DP-1");
    expect(!config.config().dock.enabled, "legacy sidecar monitor allow-list disabled the inherited global dock");
    expect(
        migrated != nullptr && migrated->enabled == true, "legacy sidecar monitor allow-list became an enabled override"
    );
    const auto settings = toml::parse_file((overlayRoot / "state" / "nythera" / "settings.toml").string());
    expect(settings["config_version"].value_or(0) == 14, "legacy settings.toml stays untouched on disk");
    expect(settings["dock"]["monitors"].is_array(), "legacy settings.toml monitors key stays untouched on disk");
  }

  checkSystemDefaultsAndLegacyAvatar();

  // A bar-inherited widget setting resolves an unset value from the bar, so an explicit value equal to the
  // widget schema default is a real override and must survive the no-op override pruning.
  const std::filesystem::path inheritRoot = root / "bar-inherit-case";
  writeFile(
      inheritRoot / "config" / "nythera" / "shell" / "config.toml",
      "[bar.default]\nshow_tooltip = false\n\n[widget.clock]\ntype = \"clock\"\n"
  );
  ::setenv("NYTHERA_CONFIG_HOME", (inheritRoot / "config").c_str(), 1);
  ::setenv("NYTHERA_STATE_HOME", (inheritRoot / "state").c_str(), 1);
  {
    ConfigService config{nythera::config::shell::validator(), nythera::config::shell::overrideEffectivenessChecker()};
    const std::vector<std::string> tooltipPath{"widget", "clock", "show_tooltip"};
    TEST_CHECK(config.setOverride(tooltipPath, true));
    // explicit widget show_tooltip = true survived pruning
    TEST_CHECK(config.hasOverride(tooltipPath));
    TEST_CHECK(config.clearOverride(tooltipPath));
    // clearing restored inheritance from the bar
    TEST_CHECK(!config.hasOverride(tooltipPath));

    const std::vector<std::string> trayOpacityPath{"widget", "tray", "drawer_background_opacity"};
    TEST_CHECK(!tray::resolvedTrayOptions(config).drawerBackgroundOpacity.has_value());
    TEST_CHECK(config.setOverride(trayOpacityPath, 0.5));
    TEST_CHECK(config.hasOverride(trayOpacityPath));
    TEST_CHECK(tray::resolvedTrayOptions(config).drawerBackgroundOpacity.value_or(0.0F) == 0.5F);
    TEST_CHECK(config.setOverride(trayOpacityPath, 1.0));
    TEST_CHECK(config.hasOverride(trayOpacityPath));
    TEST_CHECK(tray::resolvedTrayOptions(config).drawerBackgroundOpacity.value_or(0.0F) == 1.0F);
  }

  // shell.panel_anchor_bar names a bar: renaming that bar in Settings must carry the key along, or every
  // panel open without a source bar (IPC, shortcuts) fails on the stale name. Deleting it clears the key.
  const std::filesystem::path anchorRoot = root / "anchor-bar-case";
  writeFile(anchorRoot / "config" / "nythera" / "shell" / "config.toml", "");
  ::setenv("NYTHERA_CONFIG_HOME", (anchorRoot / "config").c_str(), 1);
  ::setenv("NYTHERA_STATE_HOME", (anchorRoot / "state").c_str(), 1);
  {
    ConfigService config{nythera::config::shell::validator(), nythera::config::shell::overrideEffectivenessChecker()};
    expect(config.createBarOverride("second"), "second bar was created");
    expect(config.setOverride({"shell", "panel_anchor_bar"}, std::string("default")), "anchor bar was set");
    expect(config.renameBarOverride("default", "topbar"), "anchor bar was renamed");
    expect(config.config().shell.panelAnchorBar == "topbar", "rename carried panel_anchor_bar to the new name");
    expect(config.renameBarOverride("second", "other"), "non-anchor bar was renamed");
    expect(config.config().shell.panelAnchorBar == "topbar", "renaming another bar left panel_anchor_bar alone");
    expect(config.deleteBarOverride("topbar"), "anchor bar was deleted");
    expect(config.config().shell.panelAnchorBar.empty(), "deleting the anchor bar cleared panel_anchor_bar");
  }

  // A times-only location without coordinates is migrated to custom_schedule = true on the fly. An
  // explicit true override is what opts the user out of that migration, so it must survive pruning
  // even though the no-override config resolves to the same value. Otherwise the Settings toggle
  // drops the key again and the legacy-config warning will be back.
  const std::filesystem::path customScheduleRoot = root / "custom-schedule-case";
  writeFile(
      customScheduleRoot / "config" / "nythera" / "shell" / "config.toml",
      "[location]\nsunset = \"20:30\"\nsunrise = \"07:30\"\n"
  );
  ::setenv("NYTHERA_CONFIG_HOME", (customScheduleRoot / "config").c_str(), 1);
  ::setenv("NYTHERA_STATE_HOME", (customScheduleRoot / "state").c_str(), 1);
  {
    ConfigService config{nythera::config::shell::validator(), nythera::config::shell::overrideEffectivenessChecker()};
    const std::vector<std::string> customSchedulePath{"location", "custom_schedule"};

    TEST_CHECK(config.setOverride(customSchedulePath, true));
    TEST_CHECK(config.hasOverride(customSchedulePath));
    TEST_CHECK(config.config().location.customSchedule);

    TEST_CHECK(config.setOverride(customSchedulePath, false));
    TEST_CHECK(config.hasOverride(customSchedulePath));
    TEST_CHECK(!config.config().location.customSchedule);

    expect(config.setOverride(customSchedulePath, true), "custom_schedule back to true was accepted");
    expect(config.hasOverride(customSchedulePath), "toggling custom_schedule back on kept custom_schedule in config");
    expect(config.config().location.customSchedule, "custom_schedule is active again");
  }

  if (g_failures == 0) {
    std::println("config_override_mutation_test passed");
    return 0;
  }
  return 1;
}
