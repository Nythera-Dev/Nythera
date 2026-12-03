#pragma once
#include "notification/notification.h"
#include "notification/notification_manager.h"
#include "ui/palette.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

enum class IslandNotificationTransition { None, ToCall, ToNotice };

struct IslandNotificationGlyph {
  std::string glyph;
  ColorRole colorRole = ColorRole::Primary;
};

inline IslandNotificationGlyph islandNotificationGlyph(const std::optional<NotificationPresentationHints>& hints) {
  if (hints.has_value() && !hints->titleGlyph.empty()) {
    const ColorRole role = hints->titleGlyphTone == "error" ? ColorRole::Error : ColorRole::Primary;
    return {.glyph = hints->titleGlyph, .colorRole = role};
  }
  return {.glyph = "bell", .colorRole = ColorRole::Primary};
}

inline IslandNotificationTransition islandNotificationTransition(bool call, bool queued, bool storedCall) {
  if (call && queued)
    return IslandNotificationTransition::ToCall;
  if (!call && storedCall)
    return IslandNotificationTransition::ToNotice;
  return IslandNotificationTransition::None;
}

inline bool isIslandCall(const Notification& n) {
  const auto category = n.category.value_or("");
  if (category == "call.incoming" || category == "call.ongoing")
    return true;
  auto app = n.appName + " " + n.desktopEntry.value_or("");
  auto text = n.summary + " " + n.body;
  auto lower = [](std::string& s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return std::tolower(c); });
  };
  lower(app);
  lower(text);
  const bool discord = app.contains("discord") || app.contains("vesktop");
  const bool kde = app.contains("kdeconnect") || app.contains("kde connect");
  if (kde && category == "callReceived")
    return true;
  return (discord || kde)
      && (text.contains("incoming call") || text.contains("incoming voice call") || text.contains("is calling you"));
}
