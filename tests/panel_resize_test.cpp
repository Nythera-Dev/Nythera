#include "compositors/compositor_platform.h"
#include "shell/panel/panel_manager.h"
#include "shell/wayland/layer_surface.h"
#include "shell/workspace_map/workspace_map_panel.h"
#include "test_check.h"
#include "wayland/surface.h"

class PanelResizeTestAccess {
public:
  static void checkChamferedAttachmentStartup() {
    WaylandConnection wayland;
    int outputToken = 0;
    auto* output = reinterpret_cast<wl_output*>(&outputToken);
    std::optional<AttachedPanelGeometry> published;
    PanelManager manager;
    manager.m_surface = std::make_unique<LayerSurface>(wayland, LayerSurfaceConfig{});
    manager.m_output = output;
    manager.m_attachedToBar = true;
    manager.m_islandPresentation = true;
    manager.m_regularIslandAttachment = true;
    manager.m_fullWidthIslandReveal = true;
    manager.m_islandBar.screenWrap = true;
    manager.m_islandBar.wrapChamfer = true;
    manager.m_islandBar.thickness = 40;
    manager.m_islandOutputWidth = 1920;
    manager.m_islandOutputHeight = 1080;
    manager.m_attachedBarPosition = "top";
    manager.m_sourceBarName = "top";
    manager.m_attachedIslandIndex = 2;
    manager.m_attachedCompactSpan = {1320.0F, 1500.0F};
    manager.m_attachedPanelGeometry.emplace();
    manager.m_sceneRoot = std::make_unique<Node>();
    manager.m_bgNode = manager.m_sceneRoot->addChild(std::make_unique<Node>());
    manager.m_attachedRevealClipNode = manager.m_sceneRoot->addChild(std::make_unique<Node>());
    manager.m_attachedRevealContentNode = manager.m_attachedRevealClipNode->addChild(std::make_unique<Node>());
    manager.setAttachedPanelGeometryCallback([&](wl_output* actualOutput, std::string_view bar,
                                                 std::optional<AttachedPanelGeometry> geometry) {
      TEST_CHECK(actualOutput == output && bar == "top");
      published = std::move(geometry);
    });

    const InputRect wide{830, 40, 780, 500};
    const InputRect narrow{1430, 40, 220, 140};
    for (const auto target : {wide, narrow, wide}) {
      // Supply the incoming panel's output-local origin, as openPanel does before creating the layer surface.
      manager.m_panelInsetX = 20;
      manager.m_panelInsetY = 40;
      manager.m_islandSurfaceX = static_cast<float>(target.x - manager.m_panelInsetX);
      manager.m_islandSurfaceY = 0.0F;
      manager.m_panelVisualWidth = target.width;
      manager.m_panelVisualHeight = target.height;
      manager.m_sceneRoot->setSize(static_cast<float>(target.width + 40), static_cast<float>(target.height + 40));

      manager.m_attachedIslandExpansionProgress = 0.0F;
      manager.applyAttachedReveal(0.0F);
      TEST_CHECK(!published && manager.m_attachedRevealClipNode->height() == 0.0F);

      manager.m_attachedIslandExpansionProgress = 0.5F;
      manager.applyAttachedReveal(0.0F);
      TEST_CHECK(published && published->revealProgress == 0.0F);
      TEST_CHECK(published->islandDepth == 40.0F && manager.m_attachedRevealClipNode->height() == 0.0F);
      TEST_CHECK(published->islandToolSpan[0] == std::lerp(1320.0F, static_cast<float>(target.x), 0.5F));

      manager.m_attachedIslandExpansionProgress = 1.0F;
      manager.applyAttachedReveal(0.025F);
      TEST_CHECK(published.has_value());
      const std::array<float, 4> outputRect{
          static_cast<float>(target.x), static_cast<float>(target.y), static_cast<float>(target.width),
          static_cast<float>(target.height)
      };
      TEST_CHECK(published->islandSurface == outputRect);
      TEST_CHECK(published->islandToolSpan[0] == static_cast<float>(target.x));
      TEST_CHECK(published->islandToolSpan[1] == static_cast<float>(target.x + target.width));
      const auto& clip = *manager.m_attachedRevealClipNode;
      TEST_CHECK(clip.x() + manager.m_islandSurfaceX == published->islandToolSpan[0]);
      TEST_CHECK(clip.width() == published->islandToolSpan[1] - published->islandToolSpan[0]);
      TEST_CHECK(clip.y() + manager.m_islandSurfaceY == static_cast<float>(target.y));
      TEST_CHECK(clip.height() > 0.0F);

      manager.applyAttachedReveal(0.0F);
      TEST_CHECK(published && published->islandToolSpan[0] == static_cast<float>(target.x));
      TEST_CHECK(clip.height() == 0.0F);
    }
  }

  static void checkAttachedResizeEntry() {
    WaylandConnection wayland;
    CompositorPlatform platform(wayland);
    WorkspaceMapPanel map(platform);
    PanelManager manager;
    manager.m_surface = std::make_unique<LayerSurface>(wayland, LayerSurfaceConfig{});
    manager.m_layerSurface = static_cast<LayerSurface*>(manager.m_surface.get());
    manager.m_activePanel = &map;
    manager.m_attachedToBar = true;
    manager.m_islandPresentation = true;
    manager.m_regularIslandAttachment = true;
    manager.m_panelScreenRect = {100, 120, 800, 600};
    manager.m_panelVisualWidth = 800;
    manager.m_panelVisualHeight = 600;
    // Ordinary panels attached to an island bar must reach the resize path.
    manager.beginPanelResize(790, 590);
    TEST_CHECK(manager.m_resizeDrag.active);
    // Actual dynamic-island content and content-fit panels remain excluded.
    manager.m_resizeDrag.active = false;
    manager.m_regularIslandAttachment = false;
    manager.beginPanelResize(790, 590);
    TEST_CHECK(!manager.m_resizeDrag.active);
    manager.m_regularIslandAttachment = true;
    manager.m_contentFit.enabled = true;
    manager.beginPanelResize(790, 590);
    TEST_CHECK(!manager.m_resizeDrag.active);
  }
  static InputRect target(InputRect rect, bool left, bool top, float dx, float dy, int w = 1920, int h = 1080) {
    return PanelManager::resizeTarget(rect, left, top, dx, dy, w, h, 1);
  }
};

int main() {
  PanelResizeTestAccess::checkChamferedAttachmentStartup();
  PanelResizeTestAccess::checkAttachedResizeEntry();
  const InputRect initial{100, 120, 800, 600};
  const auto grown = PanelResizeTestAccess::target(initial, false, false, 200, 100);
  TEST_CHECK(grown.x == 100 && grown.y == 120 && grown.width == 1000 && grown.height == 700);
  const auto anchored = PanelResizeTestAccess::target(initial, true, true, -60, -40);
  TEST_CHECK(anchored.x + anchored.width == 900 && anchored.y + anchored.height == 720);
  TEST_CHECK(anchored.width == 860 && anchored.height == 640);
  const auto capped = PanelResizeTestAccess::target(initial, false, false, 10000, 10000);
  TEST_CHECK(capped.x + capped.width == 1912 && capped.y + capped.height == 1072);
  const auto minimum = PanelResizeTestAccess::target(initial, false, false, -10000, -10000);
  TEST_CHECK(minimum.width == 400 && minimum.height == 280);
  // A small work area takes precedence over the preferred minimum size.
  const auto small = PanelResizeTestAccess::target({10, 10, 200, 150}, false, false, 500, 500, 320, 240);
  TEST_CHECK(small.width == 302 && small.height == 222);
}
