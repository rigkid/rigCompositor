#include "rigCompositor.h"

#include "core/RigKitEngine.h"
#include "core/pack/PackRegistry.h"
#include <memory>
#include <spdlog/spdlog.h>

namespace rigkit {

rigCompositor::rigCompositor() : IPack("rigCompositor") {
	setDescription("FBO layer compositor — SVG blend modes + path masks");
	addDependency("rigPlotComponent");
}

bool rigCompositor::init() {
	spdlog::info("[rigCompositor] init");
	return true;
}

void rigCompositor::setup() {
	spdlog::info("[rigCompositor] setup (Compositor + LayerMaskOps ready)");
}

} // namespace rigkit

namespace {
struct rigCompositorRegistrar {
	rigCompositorRegistrar() {
		rigkit::PackRegistry::instance().addFactory("rigCompositor", []() {
			return std::shared_ptr<rigkit::IPack>(std::make_shared<rigkit::rigCompositor>());
		});
	}
};
static rigCompositorRegistrar rigCompositor_auto_reg;
} // namespace
