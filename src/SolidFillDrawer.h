#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace rigkit {
namespace compositor {

/**
 * @brief Minimal solid-fill polygon drawer for FBO bake callbacks (GLES2-safe).
 * @details Expects canvas units with origin top-left (Y down), matching SVG/plot mm.
 * fillPolygon fans from the first vertex — convex regions only. Concave or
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

	void end();

  private:
	void ensureProgram();

	unsigned int m_program = 0;
	unsigned int m_vao = 0;
	unsigned int m_vbo = 0;
	bool m_ready = false;
};

} // namespace compositor
} // namespace rigkit
