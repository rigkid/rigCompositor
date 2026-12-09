#include "SolidFillDrawer.h"

#include "rendering/U_gladGlfw.h"
#include <algorithm>
#include <cmath>
#include <spdlog/spdlog.h>

namespace rigkit {
namespace compositor {
namespace {

#if defined(RIGKIT_GLES)
const char* kVert = R"GLSL(
#version 100
attribute vec2 aPos;
uniform mat4 uMVP;
void main() {
	gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
}
)GLSL";
const char* kFrag = R"GLSL(
#version 100
precision mediump float;
uniform vec4 uColor;
void main() {
	gl_FragColor = uColor;
}
)GLSL";

const char* kTexVert = R"GLSL(
#version 100
attribute vec2 aPos;
attribute vec2 aUV;
uniform mat4 uMVP;
varying vec2 vUV;
void main() {
	vUV = aUV;
	gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
}
)GLSL";
const char* kTexFrag = R"GLSL(
#version 100
precision mediump float;
uniform sampler2D uTex;
uniform float uAlpha;
varying vec2 vUV;
void main() {
	vec4 c = texture2D(uTex, vUV);
	gl_FragColor = vec4(c.rgb, c.a * uAlpha);
}
)GLSL";
#else
const char* kVert = R"GLSL(
#version 150
in vec2 aPos;
uniform mat4 uMVP;
void main() {
	gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
}
)GLSL";
const char* kFrag = R"GLSL(
#version 150
uniform vec4 uColor;
out vec4 outColor;
void main() {
	outColor = uColor;
}
)GLSL";

const char* kTexVert = R"GLSL(
#version 150
in vec2 aPos;
in vec2 aUV;
uniform mat4 uMVP;
out vec2 vUV;
void main() {
	vUV = aUV;
	gl_Position = uMVP * vec4(aPos, 0.0, 1.0);
}
)GLSL";
const char* kTexFrag = R"GLSL(
#version 150
uniform sampler2D uTex;
uniform float uAlpha;
in vec2 vUV;
out vec4 outColor;
void main() {
	vec4 c = texture(uTex, vUV);
	outColor = vec4(c.rgb, c.a * uAlpha);
}
)GLSL";
#endif

GLuint compileShader(GLenum type, const char* src, const char* tag) {
	GLuint s = glCreateShader(type);
	glShaderSource(s, 1, &src, nullptr);
	glCompileShader(s);
	GLint ok = 0;
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[512];
		glGetShaderInfoLog(s, sizeof(log), nullptr, log);
		spdlog::error("[{}] compile: {}", tag, log);
		glDeleteShader(s);
		return 0;
	}
	return s;
}

void pushTri(std::vector<float>& out, const glm::vec2& a, const glm::vec2& b, const glm::vec2& c) {
	out.push_back(a.x);
	out.push_back(a.y);
	out.push_back(b.x);
	out.push_back(b.y);
	out.push_back(c.x);
	out.push_back(c.y);
}

void pushSegmentQuad(std::vector<float>& out, const glm::vec2& a, const glm::vec2& b, float halfW) {
	const glm::vec2 d = b - a;
	const float len = glm::length(d);
	if (len < 1e-6f) {
		return;
	}
	const glm::vec2 n{-d.y / len * halfW, d.x / len * halfW};
	const glm::vec2 a0 = a - n;
	const glm::vec2 a1 = a + n;
	const glm::vec2 b0 = b - n;
	const glm::vec2 b1 = b + n;
	pushTri(out, a0, b0, b1);
	pushTri(out, a0, b1, a1);
}

} // namespace

SolidFillDrawer::SolidFillDrawer() = default;

SolidFillDrawer::~SolidFillDrawer() {
	const bool glAlive = glfwGetCurrentContext() != nullptr;
	if (m_vbo) {
		if (glAlive) {
			glDeleteBuffers(1, &m_vbo);
		}
		m_vbo = 0;
	}
	if (m_vao) {
		if (glAlive) {
			glDeleteVertexArrays(1, &m_vao);
		}
		m_vao = 0;
	}
	if (m_program) {
		if (glAlive) {
			glDeleteProgram(m_program);
		}
		m_program = 0;
	}
	if (m_texVbo) {
		if (glAlive) {
			glDeleteBuffers(1, &m_texVbo);
		}
		m_texVbo = 0;
	}
	if (m_texVao) {
		if (glAlive) {
			glDeleteVertexArrays(1, &m_texVao);
		}
		m_texVao = 0;
	}
	if (m_texProgram) {
		if (glAlive) {
			glDeleteProgram(m_texProgram);
		}
		m_texProgram = 0;
	}
}

void SolidFillDrawer::ensureProgram() {
	if (m_ready) {
		return;
	}

	GLuint vs = compileShader(GL_VERTEX_SHADER, kVert, "SolidFillDrawer");
	GLuint fs = compileShader(GL_FRAGMENT_SHADER, kFrag, "SolidFillDrawer");
	if (vs && fs) {
		m_program = glCreateProgram();
		glAttachShader(m_program, vs);
		glAttachShader(m_program, fs);
		glBindAttribLocation(m_program, 0, "aPos");
		glLinkProgram(m_program);
		GLint ok = 0;
		glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
		if (!ok) {
			char log[512];
			glGetProgramInfoLog(m_program, sizeof(log), nullptr, log);
			spdlog::error("[SolidFillDrawer] link: {}", log);
			glDeleteProgram(m_program);
			m_program = 0;
		}
	}
	if (vs) {
		glDeleteShader(vs);
	}
	if (fs) {
		glDeleteShader(fs);
	}

	if (m_program) {
		m_uMvp = glGetUniformLocation(m_program, "uMVP");
		m_uColor = glGetUniformLocation(m_program, "uColor");
		glGenVertexArrays(1, &m_vao);
		glGenBuffers(1, &m_vbo);
		glBindVertexArray(m_vao);
		glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 256, nullptr, GL_DYNAMIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 2,
							  reinterpret_cast<void*>(0));
		glBindVertexArray(0);
	}

	m_ready = (m_program != 0);
}

void SolidFillDrawer::ensureTexProgram() {
	if (m_texReady) {
		return;
	}

	GLuint vs = compileShader(GL_VERTEX_SHADER, kTexVert, "SolidFillDrawerTex");
	GLuint fs = compileShader(GL_FRAGMENT_SHADER, kTexFrag, "SolidFillDrawerTex");
	if (vs && fs) {
		m_texProgram = glCreateProgram();
		glAttachShader(m_texProgram, vs);
		glAttachShader(m_texProgram, fs);
		glBindAttribLocation(m_texProgram, 0, "aPos");
		glBindAttribLocation(m_texProgram, 1, "aUV");
		glLinkProgram(m_texProgram);
		GLint ok = 0;
		glGetProgramiv(m_texProgram, GL_LINK_STATUS, &ok);
		if (!ok) {
			char log[512];
			glGetProgramInfoLog(m_texProgram, sizeof(log), nullptr, log);
			spdlog::error("[SolidFillDrawerTex] link: {}", log);
			glDeleteProgram(m_texProgram);
			m_texProgram = 0;
		}
	}
	if (vs) {
		glDeleteShader(vs);
	}
	if (fs) {
		glDeleteShader(fs);
	}

	if (m_texProgram) {
		m_texUMvp = glGetUniformLocation(m_texProgram, "uMVP");
		m_texUTex = glGetUniformLocation(m_texProgram, "uTex");
		m_texUAlpha = glGetUniformLocation(m_texProgram, "uAlpha");
		glGenVertexArrays(1, &m_texVao);
		glGenBuffers(1, &m_texVbo);
		glBindVertexArray(m_texVao);
		glBindBuffer(GL_ARRAY_BUFFER, m_texVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 24, nullptr, GL_DYNAMIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
							  reinterpret_cast<void*>(0));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
							  reinterpret_cast<void*>(sizeof(float) * 2));
		glBindVertexArray(0);
	}

	m_texReady = (m_texProgram != 0);
}

void SolidFillDrawer::begin(float canvasW, float canvasH) {
	ensureProgram();
	if (!m_program || canvasW <= 0.f || canvasH <= 0.f) {
		return;
	}
	const float L = 0.f, R = canvasW, T = 0.f, B = canvasH;
	const float ortho[16] = {
		2.f / (R - L), 0.f, 0.f, 0.f,  0.f, 2.f / (T - B),		0.f,
		0.f,		   0.f, 0.f, -1.f, 0.f, -(R + L) / (R - L), -(T + B) / (T - B),
		0.f,		   1.f,
	};
	for (int i = 0; i < 16; ++i) {
		m_ortho[i] = ortho[i];
	}
	glUseProgram(m_program);
	glUniformMatrix4fv(m_uMvp, 1, GL_FALSE, m_ortho);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_SCISSOR_TEST);
	glEnable(GL_BLEND);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

void SolidFillDrawer::fillPolygon(const std::vector<glm::vec2>& poly, const glm::vec4& rgba) {
	if (!m_program || poly.size() < 3) {
		return;
	}
	m_scratchVerts.clear();
	m_scratchVerts.reserve(poly.size() * 2);
	for (const auto& p : poly) {
		m_scratchVerts.push_back(p.x);
		m_scratchVerts.push_back(p.y);
	}
	glUniform4f(m_uColor, rgba.r, rgba.g, rgba.b, rgba.a);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_scratchVerts.size() * sizeof(float)),
				 m_scratchVerts.data(), GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLE_FAN, 0, static_cast<GLsizei>(poly.size()));
	glBindVertexArray(0);
}

void SolidFillDrawer::fillTriangles(const std::vector<glm::vec2>& vertices,
									const std::vector<uint32_t>& indices, const glm::vec4& rgba) {
	if (!m_program || indices.size() < 3) {
		return;
	}
	m_scratchVerts.clear();
	m_scratchVerts.reserve(indices.size() * 2);
	for (uint32_t i : indices) {
		if (i >= vertices.size()) {
			return;
		}
		m_scratchVerts.push_back(vertices[i].x);
		m_scratchVerts.push_back(vertices[i].y);
	}
	glUniform4f(m_uColor, rgba.r, rgba.g, rgba.b, rgba.a);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_scratchVerts.size() * sizeof(float)),
				 m_scratchVerts.data(), GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(indices.size()));
	glBindVertexArray(0);
}

void SolidFillDrawer::fillPolylineRibbon(const std::vector<glm::vec2>& pts, bool closed,
										 float width, const glm::vec4& rgba) {
	if (!m_program || pts.size() < 2 || width <= 0.f) {
		return;
	}
	const float halfW = width * 0.5f;
	const size_t segs = closed ? pts.size() : (pts.size() - 1);
	m_scratchVerts.clear();
	m_scratchVerts.reserve(segs * 12);
	for (size_t i = 0; i < segs; ++i) {
		const glm::vec2& a = pts[i];
		const glm::vec2& b = pts[(i + 1) % pts.size()];
		pushSegmentQuad(m_scratchVerts, a, b, halfW);
	}
	if (m_scratchVerts.empty()) {
		return;
	}
	glUniform4f(m_uColor, rgba.r, rgba.g, rgba.b, rgba.a);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_scratchVerts.size() * sizeof(float)),
				 m_scratchVerts.data(), GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_scratchVerts.size() / 2));
	glBindVertexArray(0);
}

void SolidFillDrawer::fillRect(const glm::vec2& p0, const glm::vec2& p1, const glm::vec4& rgba) {
	if (!m_program) {
		return;
	}
	m_scratchVerts.clear();
	const glm::vec2 tl{p0.x, p0.y};
	const glm::vec2 tr{p1.x, p0.y};
	const glm::vec2 br{p1.x, p1.y};
	const glm::vec2 bl{p0.x, p1.y};
	pushTri(m_scratchVerts, tl, br, tr);
	pushTri(m_scratchVerts, tl, bl, br);
	glUniform4f(m_uColor, rgba.r, rgba.g, rgba.b, rgba.a);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_scratchVerts.size() * sizeof(float)),
				 m_scratchVerts.data(), GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);
}

void SolidFillDrawer::strokeRect(const glm::vec2& p0, const glm::vec2& p1, float width,
								 const glm::vec4& rgba) {
	const std::vector<glm::vec2> box = {{p0.x, p0.y}, {p1.x, p0.y}, {p1.x, p1.y}, {p0.x, p1.y}};
	fillPolylineRibbon(box, true, width, rgba);
}

void SolidFillDrawer::strokeLine(const glm::vec2& a, const glm::vec2& b, float width,
								 const glm::vec4& rgba) {
	if (!m_program || width <= 0.f) {
		return;
	}
	m_scratchVerts.clear();
	pushSegmentQuad(m_scratchVerts, a, b, width * 0.5f);
	if (m_scratchVerts.empty()) {
		return;
	}
	glUniform4f(m_uColor, rgba.r, rgba.g, rgba.b, rgba.a);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_scratchVerts.size() * sizeof(float)),
				 m_scratchVerts.data(), GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_scratchVerts.size() / 2));
	glBindVertexArray(0);
}

void SolidFillDrawer::drawTexturedRect(unsigned int tex, const glm::vec2& p0, const glm::vec2& p1,
									   float opacity, bool flipY) {
	if (!tex) {
		return;
	}
	ensureTexProgram();
	if (!m_texProgram) {
		return;
	}
	const float vTop = flipY ? 1.f : 0.f;
	const float vBot = flipY ? 0.f : 1.f;
	const float verts[24] = {
		p0.x, p0.y, 0.f, vTop, p1.x, p1.y, 1.f, vBot, p1.x, p0.y, 1.f, vTop,
		p0.x, p0.y, 0.f, vTop, p0.x, p1.y, 0.f, vBot, p1.x, p1.y, 1.f, vBot,
	};
	glUseProgram(m_texProgram);
	glUniformMatrix4fv(m_texUMvp, 1, GL_FALSE, m_ortho);
	glUniform1f(m_texUAlpha, std::clamp(opacity, 0.f, 1.f));
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, tex);
	glUniform1i(m_texUTex, 0);
	glBindVertexArray(m_texVao);
	glBindBuffer(GL_ARRAY_BUFFER, m_texVbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);
	glBindTexture(GL_TEXTURE_2D, 0);

	// Restore solid program so subsequent solid draws need no re-begin().
	if (m_program) {
		glUseProgram(m_program);
		glUniformMatrix4fv(m_uMvp, 1, GL_FALSE, m_ortho);
	}
}

void SolidFillDrawer::end() {
	glUseProgram(0);
}

} // namespace compositor
} // namespace rigkit
