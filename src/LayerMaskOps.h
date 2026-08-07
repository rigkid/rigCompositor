#pragma once

#include "CCompositePass.h"
#include "CPlotLayer.h"

#include <entt/entt.hpp>

namespace rigkit {
namespace compositor {

/** @brief True when @p layer has a PathIndex composite mask with a valid index. */
inline bool hasPathLayerMask(const entt::registry& reg, entt::entity layer) {
	if (layer == entt::null || !reg.valid(layer) || !reg.all_of<ecs::CCompositePass>(layer)) {
		return false;
	}
	const auto& pass = reg.get<ecs::CCompositePass>(layer);
	return pass.maskSource == static_cast<int>(ecs::CompositeMaskSource::PathIndex) &&
		   pass.maskPathIndex >= 0;
}

inline int layerMaskPathIndex(const entt::registry& reg, entt::entity layer) {
	if (!hasPathLayerMask(reg, layer)) {
		return -1;
	}
	return reg.get<ecs::CCompositePass>(layer).maskPathIndex;
}

/** @brief Layer that owns @p pathIndex as its PathIndex mask, or null. */
inline entt::entity findLayerForMaskPath(const entt::registry& reg, int pathIndex) {
	if (pathIndex < 0) {
		return entt::null;
	}
	for (auto [layer, pass] : reg.view<ecs::CCompositePass>().each()) {
		if (pass.maskSource == static_cast<int>(ecs::CompositeMaskSource::PathIndex) &&
			pass.maskPathIndex == pathIndex) {
			return layer;
		}
	}
	return entt::null;
}

/**
 * @brief Attach a path in the layer's CPaths bag as the FBO + soft mask.
 * @details Writes CCompositePass and mirrors mask fields onto CPlotLayer.
 */
inline void setPathLayerMask(entt::registry& reg, entt::entity layer, int pathIndex) {
	if (layer == entt::null || !reg.valid(layer) || pathIndex < 0) {
		return;
	}

	ecs::CCompositePass pass;
	pass.maskSource = static_cast<int>(ecs::CompositeMaskSource::PathIndex);
	pass.maskPathIndex = pathIndex;
	pass.blendMode = static_cast<int>(ecs::BlendMode::Normal);
	pass.dirty = true;
	if (reg.all_of<ecs::CCompositePass>(layer)) {
		pass.blendMode = reg.get<ecs::CCompositePass>(layer).blendMode;
		pass.invertMask = reg.get<ecs::CCompositePass>(layer).invertMask;
	}
	reg.emplace_or_replace<ecs::CCompositePass>(layer, pass);

	if (reg.all_of<ecs::CPlotLayer>(layer)) {
		auto& L = reg.get<ecs::CPlotLayer>(layer);
		L.maskSource = static_cast<int>(ecs::PlotMaskSource::PathIndex);
		L.maskPathIndex = pathIndex;
		L.invertMask = pass.invertMask;
	}

	ecs::markCompositePassDirty(reg, layer);
}

/** @brief Remove composite pass; clear soft-mask fields on CPlotLayer. */
inline void clearLayerMask(entt::registry& reg, entt::entity layer) {
	if (layer == entt::null || !reg.valid(layer)) {
		return;
	}
	if (reg.all_of<ecs::CCompositePass>(layer)) {
		reg.remove<ecs::CCompositePass>(layer);
	}
	if (reg.all_of<ecs::CPlotLayer>(layer)) {
		auto& L = reg.get<ecs::CPlotLayer>(layer);
		L.maskSource = static_cast<int>(ecs::PlotMaskSource::None);
		L.maskPathIndex = -1;
		L.invertMask = false;
	}
}

/** @brief Mark every composite pass dirty (coarse refresh after hierarchy edits). */
inline void markAllCompositePassesDirty(entt::registry& reg) {
	for (auto [e, pass] : reg.view<ecs::CCompositePass>().each()) {
		(void)pass;
		ecs::markCompositePassDirty(reg, e);
	}
}

} // namespace compositor
} // namespace rigkit
