#pragma once

#include <entt/entt.hpp>
#include <memory>

#include "core/U_core.h"
#include "Compositor.h"
#include "SolidFillDrawer.h"

/**
 * @brief Checkerboard + masked stripes + nested Multiply bake.
 * @details Orbiting circle mask. Press M to toggle compositor vs raw draw.
 */
class CompositorApp : public rigkit::IApp {
  public:
	CompositorApp() {
		window().width = 800;
		window().height = 800;
		window().title = "rigCompositor - compositor (M toggles)";
		window().samples = 4;
	}
	void setup() override;
	void update(float dt) override;
	void draw() override;
	void exit() override;

  private:
	void drawChecker();
	void drawStripes();
	void drawBakeGroup();
	void drawMaskCircle();
	void drawRaw();

	std::unique_ptr<rigkit::compositor::Compositor> m_compositor;
	std::unique_ptr<rigkit::compositor::SolidFillDrawer> m_drawer;

	entt::entity m_stripes{entt::null};
	entt::entity m_bakeGroup{entt::null};

	float m_time = 0.f;
	float m_maskX = 400.f;
	float m_maskY = 400.f;
	bool m_enabled = true;
	bool m_mWasDown = false;
};
