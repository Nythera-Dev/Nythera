// The validator and the settings GUI must agree on which keys a plugin widget accepts.
// Generic bar-widget settings (scale, color, anchor, capsule_*, ...) are applied to plugin
// widgets at runtime and written by the GUI, so the validator schema has to list them too,
// or `nythera config validate` warns "unknown setting" about its own output.
#include "scripting/plugin_registry.h"
#include "shell/settings/widget_settings_registry.h"
#include "test_check.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace {
  bool expect(bool condition, const char* message) {
    if (!condition) {
      std::println(stderr, "widget_settings_schema_test: {}", message);
    }
    return condition;
  }

  std::filesystem::path makeTempDir() {
    std::string pattern = (std::filesystem::temp_directory_path() / "nythera-widget-schema-XXXXXX").string();
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back('\0');
    char* result = ::mkdtemp(buffer.data());
    return result != nullptr ? std::filesystem::path(result) : std::filesystem::path{};
  }

  bool writeManifest(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
      return false;
    }
    out << text;
    return out.good();
  }

  bool hasKey(const nythera::config::schema::WidgetSettingSchema& schema, std::string_view key) {
    return std::ranges::any_of(schema, [&](const nythera::config::schema::WidgetSettingField& field) {
      return field.key == key;
    });
  }

} // namespace

int main() {
  bool ok = true;
  const auto root = makeTempDir();
  TEST_CHECK(!root.empty());

  const bool written = writeManifest(
      root / "monitor/plugin.toml",
      "id = \"me/monitor\"\n"
      "name = \"Monitor\"\n"
      "version = \"1.0.0\"\n"
      "plugin_api = 3\n"
      "[[widget]]\n"
      "id = \"summary\"\n"
      "entry = \"summary.luau\"\n"
      "[[widget.setting]]\n"
      "key = \"metric\"\n"
      "type = \"string\"\n"
      "label_key = \"settings.metric.label\"\n"
  );
  scripting::PluginRegistry registry;
  registry.setSources({root});
  registry.ensureScanned();

  const auto schema = settings::widgetSettingSchema("me/monitor:summary", nullptr, &registry);
  std::filesystem::remove_all(root);

  TEST_CHECK(written);
  // manifest setting should stay in the schema
  TEST_CHECK(hasKey(schema, "metric"));
  // host scroll gate should stay in the schema
  TEST_CHECK(hasKey(schema, "enable_scroll"));
  for (const std::string_view key :
       {"enabled", "anchor", "interactive", "scale", "font_scale", "color", "icon_color", "capsule", "capsule_fill",
        "capsule_padding", "actions"}) {
    // common widget setting missing from the plugin widget schema
    TEST_CHECK(hasKey(schema, key));
  }

  const auto activeSpecs = settings::widgetSettingSpecs("active_window", nullptr, "", false);
  const auto titleToggle =
      std::ranges::find_if(activeSpecs, [](const auto& spec) { return spec.schema.key == "vertical_title"; });
  ok = expect(titleToggle != activeSpecs.end(), "active window vertical title missing from Settings") && ok;
  if (titleToggle != activeSpecs.end()) {
    ok =
        expect(
            titleToggle->control == settings::WidgetControlKind::Bool, "vertical title must render as a Settings toggle"
        )
        && ok;
  }

  const auto taskbarSpecs = settings::widgetSettingSpecs("taskbar", nullptr, "", false);
  const auto characterLimit =
      std::ranges::find_if(taskbarSpecs, [](const auto& spec) { return spec.schema.key == "max_label_chars"; });
  ok = expect(characterLimit != taskbarSpecs.end(), "workspace character limit missing from Taskbar Settings") && ok;
  if (characterLimit != taskbarSpecs.end()) {
    ok = expect(
             characterLimit->control == settings::WidgetControlKind::Int,
             "workspace character limit must be a numeric Settings control"
         )
        && ok;
  }

  std::filesystem::remove_all(root);
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
