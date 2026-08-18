#include "CCompositePass.h"
#include "LayerMaskOps.h"

#include <cstdio>
#include <cstdlib>
#include <entt/entt.hpp>
#include <string>

int main() {
	using namespace rigkit;

	const char* modes[] = {"normal",	 "multiply",	"screen",	  "overlay",	"darken",
						   "lighten",	 "color-dodge", "color-burn", "hard-light", "soft-light",
						   "difference", "exclusion",	"hue",		  "saturation", "color",
						   "luminosity", "add",			"subtract",	  "disabled"};
	for (const char* name : modes) {
		const auto mode = ecs::blendModeFromString(name);
		const char* back = ecs::blendModeToString(mode);
		if (std::string(back) != name) {
			std::fprintf(stderr, "compositor_smoke: blend roundtrip failed %s -> %s\n", name, back);
			return 1;
		}
	}

	if (ecs::compositeMaskSourceFromString("pathEntity") != ecs::CompositeMaskSource::PathIndex) {
		std::fprintf(stderr, "compositor_smoke: pathEntity alias failed\n");
		return 1;
	}

	entt::registry reg;
	const auto layer = reg.create();
	reg.emplace<ecs::CPlotLayer>(layer);
	compositor::setPathLayerMask(reg, layer, 2);
	if (!compositor::hasPathLayerMask(reg, layer) ||
		compositor::layerMaskPathIndex(reg, layer) != 2) {
		std::fprintf(stderr, "compositor_smoke: setPathLayerMask failed\n");
		return 1;
	}
	if (!reg.all_of<ecs::CCompositePass>(layer)) {
		std::fprintf(stderr, "compositor_smoke: missing CCompositePass\n");
		return 1;
	}
	if (reg.get<ecs::CCompositePass>(layer).samples != -1) {
		std::fprintf(stderr, "compositor_smoke: CCompositePass.samples must default to inherit\n");
		return 1;
	}
	const auto& L = reg.get<ecs::CPlotLayer>(layer);
	if (L.maskPathIndex != 2 || L.maskSource != static_cast<int>(ecs::PlotMaskSource::PathIndex)) {
		std::fprintf(stderr, "compositor_smoke: CPlotLayer soft mask not synced\n");
		return 1;
	}
	if (compositor::findLayerForMaskPath(reg, 2) != layer) {
		std::fprintf(stderr, "compositor_smoke: findLayerForMaskPath failed\n");
		return 1;
	}

	compositor::clearLayerMask(reg, layer);
	if (compositor::hasPathLayerMask(reg, layer) || reg.all_of<ecs::CCompositePass>(layer)) {
		std::fprintf(stderr, "compositor_smoke: clearLayerMask failed\n");
		return 1;
	}

	std::printf("compositor_smoke ok\n");
	return 0;
}
