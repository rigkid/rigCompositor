#pragma once

#include "core/pack/IPack.h"

namespace rigkit {

/**
 * @brief FBO layer compositor for plot masks and blend modes.
 * @details CODE pack: bake/blit + LayerMaskOps. POD lives on rigPlotComponent
 * (`CCompositePass`). No ImGui. Artboard present wiring is separate.
 */
class rigCompositor : public IPack {
  public:
	rigCompositor();
	bool init() override;
	void setup() override;
};

} // namespace rigkit
