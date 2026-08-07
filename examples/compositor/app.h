#pragma once
#include "core/U_core.h"

class CompositorApp : public rigkit::IApp {
  public:
	CompositorApp() {
		window().width = 800;
		window().height = 600;
		window().title = "rigCompositor — compositor";
	}
	void setup() override;
	void update(float) override {}
	void draw() override {}
};
