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
	if (static_cast<int>(ecs::blendModeFromString("add")) != 6 ||
		static_cast<int>(ecs::blendModeFromString("color-dodge")) != 12 ||
		static_cast<int>(ecs::blendModeFromString("disabled")) != 18) {
		std::fprintf(stderr, "compositor_smoke: BlendMode ordinals do not match CRenderBlend\n");
		return 1;
	}
	const std::string glslDefs = ecs::blendModeGlslDefines();
	if (glslDefs.find("#define BLEND_ADD 6\n") == std::string::npos ||
		glslDefs.find("#define BLEND_SUBTRACT 7\n") == std::string::npos ||
		glslDefs.find("#define BLEND_COLOR_DODGE 12\n") == std::string::npos ||
		glslDefs.find("#define BLEND_COLOR 16\n") == std::string::npos ||
		glslDefs.find("#define BLEND_LUMINOSITY 17\n") == std::string::npos ||
		glslDefs.find("#define BLEND_DISABLED 18\n") == std::string::npos) {
		std::fprintf(stderr, "compositor_smoke: blendModeGlslDefines mismatch\n");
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
