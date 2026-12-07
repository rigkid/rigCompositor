#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace rigkit {
namespace compositor {

/**
 * @brief Minimal solid-fill, polyline-ribbon, and textured-quad drawer for FBO
 * bake callbacks (GLES2-safe, zero ImGui).
 * @details Expects canvas units with origin top-left (Y down), matching SVG/plot mm.
 * fillPolygon fans from the first vertex - convex regions only. Concave or
 * compound shapes (letter counters) must come pre-triangulated via fillTriangles.
 */
class SolidFillDrawer {
  public:
	SolidFillDrawer();
	~SolidFillDrawer();

	SolidFillDrawer(const SolidFillDrawer&) = delete;
	SolidFillDrawer& operator=(const SolidFillDrawer&) = delete;

	/** @brief Bind program + ortho for @p canvasW x @p canvasH (Y down). */
	void begin(float canvasW, float canvasH);

	void fillPolygon(const std::vector<glm::vec2>& poly, const glm::vec4& rgba);

	/** @brief Draw an indexed triangle list (e.g. pathEdit::fillMesh output). */
	void fillTriangles(const std::vector<glm::vec2>& vertices,
					   const std::vector<uint32_t>& indices, const glm::vec4& rgba);

	/** @brief Draw a GLES2-safe quad-strip ribbon polyline at @p width canvas units. */
	void fillPolylineRibbon(const std::vector<glm::vec2>& pts, bool closed, float width,
							const glm::vec4& rgba);

	/** @brief Draw a filled axis-aligned rectangle from @p p0 to @p p1. */
	void fillRect(const glm::vec2& p0, const glm::vec2& p1, const glm::vec4& rgba);

	/** @brief Draw an axis-aligned rectangle outline at @p width canvas units. */
	void strokeRect(const glm::vec2& p0, const glm::vec2& p1, float width, const glm::vec4& rgba);

	/** @brief Draw a single segment ribbon from @p a to @p b at @p width canvas units. */
	void strokeLine(const glm::vec2& a, const glm::vec2& b, float width, const glm::vec4& rgba);

	/**
	 * @brief Draw a textured quad from @p p0 to @p p1 in the active ortho space.
	 * @param flipY True when sampling an OpenGL FBO texture (origin bottom-left).
	 */
	void drawTexturedRect(unsigned int tex, const glm::vec2& p0, const glm::vec2& p1,
						  float opacity = 1.f, bool flipY = false);

	void end();

  private:
	void ensureProgram();
	void ensureTexProgram();

	unsigned int m_program = 0;
	unsigned int m_vao = 0;
	unsigned int m_vbo = 0;
	int m_uMvp = -1;
	int m_uColor = -1;
	bool m_ready = false;

	unsigned int m_texProgram = 0;
	unsigned int m_texVao = 0;
	unsigned int m_texVbo = 0;
	int m_texUMvp = -1;
	int m_texUTex = -1;
	int m_texUAlpha = -1;
	bool m_texReady = false;

	float m_ortho[16] = {};
	std::vector<float> m_scratchVerts;
};

} // namespace compositor
} // namespace rigkit
