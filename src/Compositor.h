#pragma once

#include <glm/glm.hpp>
#include <entt/entt.hpp>
#include <functional>
#include <unordered_map>
#include <vector>
#include "CCompositePass.h"

namespace rigkit {

class RigKitEngine;

namespace compositor {

/**
 * @brief FBO bake + SVG blend blit for layer composite passes.
 * @details Uses sampler2D (GLES2 / Pi). Callers supply draw callbacks for color
 * bake and optional mask bake - this pack does not walk a plot layer tree.
 *
 * Nested passes: call composite() from a parent drawColor callback. Each pass
 * pushes its FBO bind (and viewport) so the parent framebuffer is restored.
 *
 * Layer FBO MSAA: `setSamples(-1)` inherits `window().samples`. A pass may
 * override with `CCompositePass::samples`. GLES without a multisample+resolve
 * extension falls back to 1 and logs. Backdrop copy stays `glCopyTexSubImage2D`
 * for 1-sample dests; MSAA dests resolve with blit when the extension exists.
 *
 * ImGui artboards: call bake() then presentTexture() + AddImage (mask already
 * resolved into the present tex when a mask is active).
 */
class Compositor {
  public:
	static constexpr int kMaxPassDepth = 16;

	Compositor();
	~Compositor();

	Compositor(const Compositor&) = delete;
	Compositor& operator=(const Compositor&) = delete;

	void setCanvasSize(int width, int height);
	glm::vec2 canvasSize() const { return m_canvasSize; }

	void setBakeScale(float scale);
	float bakeScale() const { return m_bakeScale; }

	/**
	 * @brief Default bake-FBO MSAA for passes that leave `CCompositePass::samples` at -1.
	 * @details -1 inherits `window().samples` via @ref setEngine. 0 is off. Recreates
	 * cached FBOs.
	 */
	void setSamples(int samples);
	int samples() const { return m_samples; }

	/**
	 * @brief Host engine for `window().samples` when compositor/pass samples are -1.
	 * @details Same pattern as Canvas. Null means inherit falls through to 0.
	 */
	void setEngine(RigKitEngine* engine) { m_engine = engine; }
	RigKitEngine* engine() const { return m_engine; }

	void clearCache();

	using DrawFn = std::function<void()>;

	/**
	 * @brief Bake color (+ mask) into cache; resolve mask into present tex.
	 * @return true when a presentable texture is ready.
	 */
	bool bake(entt::entity key, ecs::CCompositePass& pass, const DrawFn& drawColor,
			  const DrawFn& drawMask = {});

	/**
	 * @brief Bake then blit onto the currently bound framebuffer (GL canvas path).
	 */
	void composite(entt::entity key, ecs::CCompositePass& pass, const DrawFn& drawColor,
				   const DrawFn& drawMask = {});

	/** @brief Texture for ImGui AddImage / blit (mask-resolved when masked). */
	unsigned int presentTexture(entt::entity key) const;

	/** @brief Raw color bake texture (pre-mask), or 0. */
	unsigned int colorTexture(entt::entity key) const;

  private:
	struct PassFbo {
		unsigned int fbo = 0;
		unsigned int resolveFbo = 0;
		unsigned int color = 0;
		unsigned int colorRbo = 0;
		int width = 0;
		int height = 0;
		int samples = 1;
		bool resolveDirty = false;
	};

	struct PassCache {
		PassFbo color;
		PassFbo mask;
		PassFbo resolved;
	};

	bool ensureFbo(PassFbo& fbo, int width, int height, int samples);
	void destroyFbo(PassFbo& fbo);
	void resolveFbo(PassFbo& fbo);
	bool ensurePassFbos(PassCache& cache, int width, int height, bool needMask, int samples);
	int effectiveSamples(const ecs::CCompositePass& pass) const;
	bool ensureBackdrop(int width, int height);
	void captureBackdrop(int width, int height);
	void ensureBlendShader();
	void ensureResolveShader();
	void resolveMask(PassCache& cache, bool invertMask);
	void blitPass(const PassCache& cache, const ecs::CCompositePass& pass, bool needMask,
				  const glm::vec2& canvas);

	void beginFbo(PassFbo& fbo);
	void endFbo();

	struct FboBind {
		int fbo = 0;
		int viewport[4] = {0, 0, 0, 0};
		int samples = 1;
	};

	glm::vec2 m_canvasSize{0.f, 0.f};
	float m_bakeScale{1.f};
	int m_samples = -1;
	RigKitEngine* m_engine = nullptr;
	int m_boundSamples = 1;
	std::unordered_map<entt::entity, PassCache> m_cache;

	PassFbo m_backdrop;
	PassFbo m_whiteMask;
	unsigned int m_program = 0;
	unsigned int m_resolveProgram = 0;
	int m_uTex0 = -1;
	int m_uMaskTex = -1;
	int m_uBackdropTex = -1;
	int m_uBackdropSize = -1;
	int m_uBlendMode = -1;
	int m_uUseMask = -1;
	int m_uMvp = -1;
	int m_uRect = -1;
	int m_uResTex0 = -1;
	int m_uResMaskTex = -1;
	int m_uResInvertMask = -1;
	unsigned int m_quadVao = 0;
	unsigned int m_quadVbo = 0;
	std::vector<FboBind> m_fboStack;
	int m_passDepth = 0;
	bool m_shaderReady = false;
	bool m_resolveReady = false;
};

} // namespace compositor
} // namespace rigkit
