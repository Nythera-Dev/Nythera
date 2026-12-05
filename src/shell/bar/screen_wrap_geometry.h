#pragma once

#include <algorithm>
#include <array>
#include <string_view>

namespace screen_wrap {
  struct Rect {
    int x = 0, y = 0, width = 0, height = 0;
  };

  struct Geometry {
    int width, height, left, top, right, bottom, radius;
    // Disjoint buffers. No full-screen buffer.
    std::array<Rect, 4> strips;
  };

  inline Geometry geometry(
      int width, int height, int rail, int radius, int thickness, std::string_view edge, bool full, int outline = 0
  ) {
    width = std::max(1, width);
    height = std::max(1, height);
    rail = std::clamp(rail, 1, std::max(1, std::min(width, height) / 4));
    Geometry g{width, height, rail, rail, rail, rail, 0, {}};
    if (full) {
      const bool vertical = edge == "left" || edge == "right";
      const int depth = std::clamp(thickness, rail, std::max(rail, (vertical ? width : height) - rail - 2));
      if (edge == "left")
        g.left = depth;
      else if (edge == "right")
        g.right = depth;
      else if (edge == "bottom")
        g.bottom = depth;
      else
        g.top = depth;
    }
    g.radius =
        std::clamp(radius, 0, std::max(0, std::min(width - g.left - g.right, height - g.top - g.bottom) / 2 - 1));
    // An inside outline needs buffer space even with square (zero-radius) corners.
    const int padding = std::clamp(
        std::max(g.radius, outline), 0,
        std::max(0, std::min(width - g.left - g.right, height - g.top - g.bottom) / 2 - 1)
    );
    const int topEnd = g.top + padding;
    const int bottomStart = height - g.bottom - padding;
    g.strips = {
        {{0, 0, width, topEnd},
         {0, bottomStart, width, height - bottomStart},
         {0, topEnd, g.left + padding, bottomStart - topEnd},
         {width - g.right - padding, topEnd, g.right + padding, bottomStart - topEnd}}
    };
    return g;
  }

  inline void reserveIslandSpace(Geometry& g, std::string_view edge, int depth) {
    if (edge == "top" || edge == "bottom") {
      const bool top = edge == "top";
      auto& strip = g.strips[top ? 0 : 1];
      const int other = g.strips[top ? 1 : 0].height;
      strip.height = std::max(strip.height, std::min(depth, g.height - other - 1));
      strip.y = top ? 0 : g.height - strip.height;
      for (int i : {2, 3}) {
        g.strips[i].y = g.strips[0].height;
        g.strips[i].height = g.height - g.strips[0].height - g.strips[1].height;
      }
    } else {
      const bool left = edge == "left";
      auto& strip = g.strips[left ? 2 : 3];
      const int other = g.strips[left ? 3 : 2].width;
      strip.width = std::max(strip.width, std::min(depth, g.width - other - 1));
      strip.x = left ? 0 : g.width - strip.width;
    }
  }

  // Keep the left backing at the output origin in a single buffer. Changes
  // to the top or bottom strip height then leave its entire coverage in place.
  inline void keepLeftBackingOnOneStrip(Geometry& g, int minimumWidth) {
    if (minimumWidth <= 0) {
      return;
    }
    auto& left = g.strips[2];
    const int leftWidth = std::max(left.width, std::min(minimumWidth, g.width - 1));
    left = {0, 0, leftWidth, g.height};
    for (int i : {0, 1}) {
      g.strips[i].x = leftWidth;
      g.strips[i].width = g.width - leftWidth;
    }
    auto& right = g.strips[3];
    right.x = std::max(right.x, leftWidth);
    right.width = g.width - right.x;
  }
} // namespace screen_wrap
