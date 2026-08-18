#pragma once

#include "core/pack/IPack.h"

namespace rigkit {

/**
 * @brief FBO layer compositor for plot masks and blend modes.
 * @details CODE pack: bake/blit + LayerMaskOps. Apps own a `Compositor`
 * instance (GL lifetime). POD lives on rigPlotComponent (`CCompositePass`).
 * No ImGui. Artboard / layer-tree present wiring stays with the caller.
 */
class rigCompositor : public IPack {
  public:
	rigCompositor();
	bool init() override;
	void setup() override;
};

} // namespace rigkit
