#include "rigCompositor.h"

#include <memory>
#include <spdlog/spdlog.h>
#include "core/pack/PackRegistry.h"

namespace rigkit {

rigCompositor::rigCompositor() : IPack("rigCompositor") {}

bool rigCompositor::init() {
	spdlog::info("[rigCompositor] init");
	return true;
}

void rigCompositor::setup() {
	spdlog::info("[rigCompositor] setup");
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
