#include "app.h"

#include "core/RigKitEngine.h"
#include "core/pack/MPack.h"
#include "packs/rigComponent/src/rigComponent.h"
#include "packs/rigCompositor/src/rigCompositor.h"
#include "packs/rigPlotComponent/src/rigPlotComponent.h"

void CompositorApp::setup() {
	spdlog::info("compositor — pack load smoke");
	m_engine->setClearColor(0.12f, 0.14f, 0.18f, 1.0f);

	auto* packs = m_engine->getPackManager();
	if (!packs) {
		return;
	}
	packs->registerPack(std::make_shared<rigkit::rigComponent>());
	packs->registerPack(std::make_shared<rigkit::rigPlotComponent>());
	packs->registerPack(std::make_shared<rigkit::rigCompositor>());
	packs->initAll();
	packs->setupAll();
}
