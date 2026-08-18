#pragma once

#include "CCompositePass.h"

#include <entt/entt.hpp>
#include <functional>
#include <glm/glm.hpp>
#include <unordered_map>
#include <vector>

namespace rigkit {
namespace compositor {

/**
 * @brief FBO bake + SVG blend blit for layer composite passes.
 * @details Uses sampler2D (GLES2 / Pi). Callers supply draw callbacks for color
 * bake and optional mask bake — this pack does not walk a plot layer tree.
 *
 * Nested passes: call composite() from a parent drawColor callback. Each pass
 * pushes its FBO bind (and viewport) so the parent framebuffer is restored.
 *
 * Backdrop capture uses glCopyTexSubImage2D (no glBlitFramebuffer) so Pi GLES2
 * stays on the happy path.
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
		unsigned int color = 0;
		int width = 0;
		int height = 0;
	};

	struct PassCache {
		PassFbo color;
		PassFbo mask;
		PassFbo resolved;
	};

	bool ensureFbo(PassFbo& fbo, int width, int height);
	void destroyFbo(PassFbo& fbo);
	bool ensurePassFbos(PassCache& cache, int width, int height, bool needMask);
	bool ensureBackdrop(int width, int height);
	void captureBackdrop(int width, int height);
	void ensureBlendShader();
	void ensureResolveShader();
	void resolveMask(PassCache& cache, bool invertMask);
	void blitPass(const PassCache& cache, const ecs::CCompositePass& pass, bool needMask,
				  const glm::vec2& canvas);

	void beginFbo(const PassFbo& fbo);
	void endFbo();

	struct FboBind {
		int fbo = 0;
		int viewport[4] = {0, 0, 0, 0};
	};

	glm::vec2 m_canvasSize{0.f, 0.f};
	float m_bakeScale{1.f};
	std::unordered_map<entt::entity, PassCache> m_cache;

	PassFbo m_backdrop;
	PassFbo m_whiteMask;
	unsigned int m_program = 0;
	unsigned int m_resolveProgram = 0;
	unsigned int m_quadVao = 0;
	unsigned int m_quadVbo = 0;
	std::vector<FboBind> m_fboStack;
	int m_passDepth = 0;
	bool m_shaderReady = false;
	bool m_resolveReady = false;
};

} // namespace compositor
} // namespace rigkit
