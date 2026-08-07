#include "SolidFillDrawer.h"

#include "rendering/U_gladGlfw.h"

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
#endif

} // namespace

SolidFillDrawer::SolidFillDrawer() = default;

SolidFillDrawer::~SolidFillDrawer() {
	if (m_vbo) {
		glDeleteBuffers(1, &m_vbo);
		m_vbo = 0;
	}
	if (m_vao) {
		glDeleteVertexArrays(1, &m_vao);
		m_vao = 0;
	}
	if (m_program) {
		glDeleteProgram(m_program);
		m_program = 0;
	}
}

void SolidFillDrawer::ensureProgram() {
	if (m_ready) {
		return;
	}

	auto compile = [](GLenum type, const char* src) -> GLuint {
		GLuint s = glCreateShader(type);
		glShaderSource(s, 1, &src, nullptr);
		glCompileShader(s);
		GLint ok = 0;
		glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
		if (!ok) {
			char log[512];
			glGetShaderInfoLog(s, sizeof(log), nullptr, log);
			spdlog::error("[SolidFillDrawer] compile: {}", log);
			glDeleteShader(s);
			return 0;
		}
		return s;
	};

	GLuint vs = compile(GL_VERTEX_SHADER, kVert);
	GLuint fs = compile(GL_FRAGMENT_SHADER, kFrag);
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
		glGenVertexArrays(1, &m_vao);
		glGenBuffers(1, &m_vbo);
		glBindVertexArray(m_vao);
		glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 256, nullptr, GL_DYNAMIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 2, reinterpret_cast<void*>(0));
		glBindVertexArray(0);
	}

	m_ready = (m_program != 0);
}

void SolidFillDrawer::begin(float canvasW, float canvasH) {
	ensureProgram();
	if (!m_program || canvasW <= 0.f || canvasH <= 0.f) {
		return;
	}
	glUseProgram(m_program);
	const float L = 0.f, R = canvasW, T = 0.f, B = canvasH;
	const float ortho[16] = {
		2.f / (R - L),	 0, 0, 0, 0, 2.f / (T - B), 0, 0, 0, 0, -1.f, 0,
		-(R + L) / (R - L), -(T + B) / (T - B), 0, 1.f,
	};
	glUniformMatrix4fv(glGetUniformLocation(m_program, "uMVP"), 1, GL_FALSE, ortho);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void SolidFillDrawer::fillPolygon(const std::vector<glm::vec2>& poly, const glm::vec4& rgba) {
	if (!m_program || poly.size() < 3) {
		return;
	}
	std::vector<float> verts;
	verts.reserve(poly.size() * 2);
	for (const auto& p : poly) {
		verts.push_back(p.x);
		verts.push_back(p.y);
	}
	glUniform4f(glGetUniformLocation(m_program, "uColor"), rgba.r, rgba.g, rgba.b, rgba.a);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)), verts.data(),
				 GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLE_FAN, 0, static_cast<GLsizei>(poly.size()));
	glBindVertexArray(0);
}

void SolidFillDrawer::fillTriangles(const std::vector<glm::vec2>& vertices,
									const std::vector<uint32_t>& indices, const glm::vec4& rgba) {
	if (!m_program || indices.size() < 3) {
		return;
	}
	std::vector<float> verts;
	verts.reserve(indices.size() * 2);
	for (uint32_t i : indices) {
		if (i >= vertices.size()) {
			return;
		}
		verts.push_back(vertices[i].x);
		verts.push_back(vertices[i].y);
	}
	glUniform4f(glGetUniformLocation(m_program, "uColor"), rgba.r, rgba.g, rgba.b, rgba.a);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
				 verts.data(), GL_DYNAMIC_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(indices.size()));
	glBindVertexArray(0);
}

void SolidFillDrawer::end() {
	glUseProgram(0);
}

} // namespace compositor
} // namespace rigkit
