#pragma once

#include "ui/builders.h"
#include "ui/controls/button.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace nythera::shell {

  inline std::unique_ptr<Button>
  makeJobControlButton(std::string label, std::string glyph, float scale, bool destructive = false) {
    const auto normalRole = destructive ? ColorRole::Error : ColorRole::OnSurface;
    const auto activeRole = destructive ? ColorRole::Error : ColorRole::Primary;
    return ui::button({
        .text = std::move(label),
        .glyph = std::move(glyph),
        .fontSize = Style::fontSizeCaption * scale,
        .glyphSize = Style::fontSizeCaption * scale,
        .paddingV = 2.0F * scale,
        .paddingH = 0.0F,
        .radius = 0.0F,
        .configure = [normalRole, activeRole](Button& button) {
          button.setMinHeight(0.0F);
          button.setCustomPalette(
              Button::ButtonPalette{
                  .borderWidth = 0.0F,
                  .normal =
                      {
                          .bg = clearColorSpec(),
                          .border = clearColorSpec(),
                          .label = colorSpecFromRole(normalRole),
                      },
                  .hover =
                      {
                          .bg = clearColorSpec(),
                          .border = clearColorSpec(),
                          .label = colorSpecFromRole(activeRole),
                      },
                  .pressed =
                      {
                          .bg = clearColorSpec(),
                          .border = clearColorSpec(),
                          .label = colorSpecFromRole(activeRole),
                      },
                  .disabled =
                      {
                          .bg = clearColorSpec(),
                          .border = clearColorSpec(),
                          .label = colorSpecFromRole(
                              normalRole, 0.55F /* palette-alpha-exception: Disabled borderless job control label. */
                          ),
                      },
                  .selected = std::nullopt,
              }
          );
        },
    });
  }

} // namespace nythera::shell
