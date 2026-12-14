#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <entt/entt.hpp>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "CCompositePass.h"
#include "CPaths.h"
#include "CTexts.h"
#include "Compositor.h"
#include "SolidFillDrawer.h"
#include "VectorMeshCache.h"

namespace rigkit {

class MEcs;
class RigKitEngine;

namespace compositor {

/**
 * @brief UI-free GLES2/GL SUDE vector scene renderer over ECS plot/vector layers.
 * @details Reads `CPlotLayer`, `CPaths`, `CTexts`, `CImages`, and `CCompositePass`
 * directly from `MEcs` with zero Dear ImGui dependency.
 *
 * Caching:
 * - CPU contours, Clipper2/earcut fill meshes, stroke meshes, and dashed contours
 *   are cached by content hash in @ref pathEdit::VectorMeshCache.
 * - Masked `CCompositePass` layers cache their resolved FBO textures per content hash.
 * - The composed scene FBO texture is cached by full-scene content hash + quantized
 *   bake scale, so panning, idling, or hovering skips all tessellation and GL draw calls.
 *
 * Author panels (`*Ui`) call @ref bakeTexture and display the returned GL texture id
 * via `ImGui::Image` (`PresentImage.h`); Show-mode hosts without `rigImGui` call
 * @ref drawToCurrentFramebuffer during SUDE `Draw`.
 */
class VectorSceneRenderer {
  public:
	struct Options {
		RigKitEngine* engine = nullptr;
		float flattenTolMm = 0.12f;
		/// Desired bake resolution in pixels per document unit (mm). Quantized internally
		/// to LOD steps and clamped to GPU texture limits so smooth zoom avoids thrashing.
		float pixelsPerMm = 2.f;
		bool outlineMode = false;
		/// Optional resolver for placed `CImages` (href -> GL texture id, 0 if missing).
		std::function<unsigned int(const std::string& href)> resolveImageTexture;
		/// Optional resolver for `CTexts` font path (returns file path; empty uses
		/// `item.fontPath`).
		std::function<std::string(const ecs::TextItem&)> resolveFontPath;
	};

	VectorSceneRenderer() = default;
	~VectorSceneRenderer() = default;

	VectorSceneRenderer(const VectorSceneRenderer&) = delete;
	VectorSceneRenderer& operator=(const VectorSceneRenderer&) = delete;

	/**
	 * @brief Bake (if dirty) and return the resolved scene GL texture id (0 on failure).
	 * @details Texture origin follows OpenGL FBO convention (bottom-left); in ImGui
	 * `AddImage`, pass UV0=(0,1), UV1=(1,0).
	 */
	unsigned int bakeTexture(MEcs& ecs, const std::vector<entt::entity>& layers, float paperW,
							 float paperH, const Options& opts);

	/**
	 * @brief SUDE Show-mode Draw: bake (if dirty) and blit the document fitted into @p viewW x @p
	 * viewH.
	 * @details Works with `rigImGui` detached.
	 */
	void drawToCurrentFramebuffer(MEcs& ecs, const std::vector<entt::entity>& layers, float paperW,
								  float paperH, float viewW, float viewH, const Options& opts);

	/** @brief Last baked scene texture id (0 if never baked or cleared). */
	unsigned int textureId() const;

	/** @brief Drop all cached meshes, shaped texts, and GL FBOs (call on session switch / Exit). */
	void clearCache();

	/** @brief Quantize @p pixelsPerMm to LOD steps and clamp for Pi/GLES VRAM safety. */
	static float quantizeBakeScale(float pixelsPerMm, float paperW, float paperH);

  private:
	struct CompositeCacheEntry {
		uint64_t hash = 0;
		uint64_t lastGen = 0;
	};

	struct ShapedTextEntry {
		uint64_t lastGen = 0;
		ecs::CPaths shaped;
	};

	const ecs::CPaths& cachedShapedText(const ecs::TextItem& item, const std::string& fontPath,
										uint64_t key);
	bool ensureMaskedLayer(MEcs& ecs, entt::entity layerEntity, int bakeW, int bakeH,
						   float bakeScale, float tolMm, const Options& opts);
	void drawContoursRibbon(const std::vector<std::vector<glm::vec2>>& contours, float widthMm,
							const glm::vec4& rgba);
	void pruneUnused();

	Compositor m_layerCompositor;
	Compositor m_sceneCompositor;
	SolidFillDrawer m_fill;
	pathEdit::VectorMeshCache m_meshCache;
	ecs::CCompositePass m_scenePass;

	uint64_t m_frameGen = 0;
	uint64_t m_lastSceneHash = 0;
	bool m_hasSceneHash = false;

	std::unordered_map<entt::entity, CompositeCacheEntry> m_layerHashes;
	std::unordered_map<uint64_t, ShapedTextEntry> m_textCache;
};

} // namespace compositor
} // namespace rigkit
