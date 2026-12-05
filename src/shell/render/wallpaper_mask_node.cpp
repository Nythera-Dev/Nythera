#include "shell/render/wallpaper_mask_node.h"

#include "render/backend/render_backend.h"

void WallpaperMaskNode::draw(RenderBackend& backend, const CustomDrawContext& /*context*/) const {
  if (!m_params.has_value() || m_params->texture == 0) {
    return;
  }
  backend.setBlendMode(RenderBlendMode::DestinationOut);
  backend.drawWallpaperMask(*m_params);
  backend.setBlendMode(RenderBlendMode::PremultipliedAlpha);
}
