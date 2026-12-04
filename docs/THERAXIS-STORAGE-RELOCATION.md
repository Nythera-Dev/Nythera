# One-off Nythera storage relocation on Theraxis

Theraxis completed the cutover and live acceptance on 2026-12-04. Retain the original sources and rollback archive until cleanup is separately authorised.

Run this during the separately authorised cutover. The commands use Theraxis's default Nythera roots, as verified against the running Shell. If the launch environment changes, confirm the effective roots before copying. Nythera-specific home overrides take precedence over their XDG equivalents and the resolver appends `nythera/` to either base.

## Copy map

| Current location                                                                           | New location                                                        |
| ------------------------------------------------------------------------------------------ | ------------------------------------------------------------------- |
| `~/.config/nythera/theme.toml`                                                             | `~/.config/nythera/shared/theme.toml`                               |
| `~/.config/nythera/palettes/`                                                              | `~/.config/nythera/shared/palettes/`                                |
| `~/.local/state/nythera/shell/recently_used.json`                                          | `~/.local/state/nythera/shell/history/recently_used.json`           |
| `~/.local/state/nythera/shell/notification_history.enc` and `notification_history_assets/` | Same names in `~/.local/state/nythera/shell/notifications/`         |
| `~/.local/state/nythera/shell/screen_time.json` and `usage_counts.json`                    | Same names in `~/.local/state/nythera/shell/usage/`                 |
| `~/.local/state/nythera/nythera-shell/`                                                    | `~/.local/state/nythera/shell/logs/`                                |
| `~/.local/state/nythera/community-palettes/`                                               | `~/.local/state/nythera/shared/community-palettes/`                 |
| `~/.local/state/nythera/plugins/{sources,materialized,data}/`                              | `~/.local/state/nythera/shell/plugins/{sources,materialized,data}/` |
| `~/.local/share/nythera/plugins/`                                                          | `~/.local/share/nythera/shell/plugins/` (copy only if present)      |
| `~/.local/share/nythera/config-schemas/`                                                   | `~/.local/share/nythera/shared/config-schemas/`                     |

Shell already reads `~/.config/nythera/shell/config.toml` for settings. User-defined templates now resolve relative paths from that file's directory. Review relative paths in any custom templates before the first launch. Check relative symlinks and TOML includes in the shared theme when copying it one level deeper.

Keep Shell's `state.toml`, `.setup-complete`, `instance.id`, `clipboard/` and `community-templates/` at their existing locations under `~/.local/state/nythera/shell/`. Use that Shell tree as the source of current state. Theraxis also has older root-level copies from earlier layouts. Keep the existing encryption key source so Shell can decrypt the copied notification history and images.

`wallpaper_shuffle.json` is a standalone Noctalia-derived state file at `~/.local/state/nythera/shell/wallpaper_shuffle.json`. Its location, format and lifecycle are outside this reorganisation. Theraxis has no file at that path or at the legacy state root, so the copy map has no shuffle entry.

Shell uses these cache paths after cutover.

| Current location                             | New location                           |
| -------------------------------------------- | -------------------------------------- |
| `~/.cache/nythera/weather.json`              | `~/.cache/nythera/shell/weather.json`  |
| `~/.cache/nythera/location.json`             | `~/.cache/nythera/shell/location.json` |
| `~/.cache/nythera/thumbnails/`               | `~/.cache/nythera/shell/thumbnails/`   |
| `~/.cache/nythera/avatar.png`                | `~/.cache/nythera/shell/avatar.png`    |
| `~/.cache/nythera/calendar/`                 | `~/.cache/nythera/shell/calendar/`     |
| `~/.local/state/nythera/shell/plugin-cache/` | `~/.cache/nythera/shell/plugin-cache/` |

The copy block includes the encrypted calendar cache if present to preserve last-known events before the first successful sync. Shell regenerates the other caches. Leave older logs and caches outside the copy map in place.

## Cutover

1. Use an unlocked session. Back up the current Nythera config, state and data and retain the matching development binaries and library for rollback. Close Files and stop Shell cleanly with `nythera stop`. Wait for both to exit before copying so their final state writes are included. Keep the apps stopped through the copy and build.
2. Run the following block as the desktop user. It preserves sources for rollback, refuses existing destinations, and skips absent optional sources. Confirm the copy map above against the stopped profile before running.

```bash
bash <<'BASH'
set -euo pipefail
umask 077
config_root="$HOME/.config/nythera"
state_root="$HOME/.local/state/nythera"
data_root="$HOME/.local/share/nythera"
cache_root="$HOME/.cache/nythera"
shell_state="$state_root/shell"

sources=(
  "$config_root/theme.toml"
  "$config_root/palettes"
  "$shell_state/recently_used.json"
  "$shell_state/notification_history.enc"
  "$shell_state/notification_history_assets"
  "$shell_state/screen_time.json"
  "$shell_state/usage_counts.json"
  "$state_root/nythera-shell"
  "$state_root/community-palettes"
  "$state_root/plugins/sources"
  "$state_root/plugins/materialized"
  "$state_root/plugins/data"
  "$data_root/plugins"
  "$data_root/config-schemas"
  "$cache_root/calendar"
)
destinations=(
  "$config_root/shared/theme.toml"
  "$config_root/shared/palettes"
  "$shell_state/history/recently_used.json"
  "$shell_state/notifications/notification_history.enc"
  "$shell_state/notifications/notification_history_assets"
  "$shell_state/usage/screen_time.json"
  "$shell_state/usage/usage_counts.json"
  "$shell_state/logs"
  "$state_root/shared/community-palettes"
  "$shell_state/plugins/sources"
  "$shell_state/plugins/materialized"
  "$shell_state/plugins/data"
  "$data_root/shell/plugins"
  "$data_root/shared/config-schemas"
  "$cache_root/shell/calendar"
)

for destination in "${destinations[@]}"; do
  if [[ -e "$destination" || -L "$destination" ]]; then
    printf 'Destination already exists: %s\n' "$destination" >&2
    exit 1
  fi
done

for i in "${!sources[@]}"; do
  source_path="${sources[i]}"
  destination="${destinations[i]}"
  if [[ ! -e "$source_path" && ! -L "$source_path" ]]; then
    printf 'Source absent: %s\n' "$source_path"
    continue
  fi
  mkdir -p -- "$(dirname -- "$destination")"
  cp -aT --update=none-fail -- "$source_path" "$destination"
done

python3 - "$state_root/plugins/data/ishan0121/wallpaper-deck" \
  "$shell_state/plugins/data/ishan0121/wallpaper-deck" <<'PY'
import json
import os
from pathlib import Path
import stat
import sys
import tempfile

old_root, new_root = map(Path, sys.argv[1:])
old_prefix = str(old_root) + "/"
new_prefix = str(new_root) + "/"
updates = []

for name in ("cache.json", "deck.json"):
    path = new_root / name
    if not path.exists():
        continue
    if path.is_symlink():
        raise SystemExit(f"Inspect the symlink before editing {path}")
    original = json.loads(path.read_text(encoding="utf-8"))
    count = 0

    def relocate(value):
        global count
        if isinstance(value, dict):
            return {key: relocate(item) for key, item in value.items()}
        if isinstance(value, list):
            return [relocate(item) for item in value]
        if isinstance(value, str) and value.startswith(old_prefix):
            suffix = value[len(old_prefix):]
            if (old_root / suffix).is_file() and not (new_root / suffix).is_file():
                raise SystemExit(f"Copied Wallpaper Deck file missing: {new_root / suffix}")
            count += 1
            return new_prefix + suffix
        return value

    rewritten = relocate(original)
    print(f"{name}: {count} Wallpaper Deck paths to update")
    if count:
        updates.append((path, rewritten))

for path, data in updates:
    mode = stat.S_IMODE(path.stat().st_mode)
    fd, temp = tempfile.mkstemp(dir=path.parent, prefix=f".{path.name}.")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as output:
            os.fchmod(output.fileno(), mode)
            json.dump(data, output, ensure_ascii=False, indent=2)
            output.write("\n")
        os.replace(temp, path)
    finally:
        Path(temp).unlink(missing_ok=True)
PY
BASH
```

3. Verify the copied theme, palettes, state records, plugin trees and schemas before launch. If the copy stops, keep both sets and inspect the error before continuing. The copy step leaves the original Wallpaper Deck documents and artwork available for rollback.
4. Run `just build` in NytheraLib, then `just install debug` to the approved user-local development prefix. Run `just build` in Shell and Files against that library. Run the focused checks before starting either app. Start from the established launch environment with `NoNewPrivs: 0` and confirm the running Shell also reports `NoNewPrivs: 0` in `/proc/<nythera-pid>/status`.
5. Check shared theme and palettes in both apps, one enabled template, Shell settings and state, clipboard and notification history, recent results, screen time, the new Shell log, enabled plugins and Wallpaper Deck's existing deck. Check lock and unlock during the authorised acceptance session. If rollback is needed, stop both apps and use the backed-up binaries and matching library. Restore the profile snapshot if the new apps have written to paths shared by both versions.

This runbook covers Theraxis's already split profile. The older Stage 6 cutover and its journals belong to the earlier layout.

## Reviewed compatibility details

- Shell logging accepts an absolute `NYTHERA_STATE_HOME`. The general state resolver also accepts relative overrides. Theraxis uses the default absolute state root.
- The legacy state-root check can affect KWin helper script placement when a legacy profile has a `shell/` directory with neither `state.toml` nor `.setup-complete`. Theraxis has both markers.
- Production Shell and Files use the state-based logger. The historical zero-argument Lib overload used by Lib tests retains its cache destination.
