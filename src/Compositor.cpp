#include "Compositor.h"

#include "rendering/U_gladGlfw.h"
#include "core/IApp.h"
#include "core/RigKitEngine.h"
#include "rendering/MsaaSupport.h"

#include <algorithm>
#include <cmath>
#include <spdlog/spdlog.h>

namespace rigkit {
namespace compositor {
namespace {

int maxGlTextureSize() {
	static int cached = 0;
	if (cached <= 0) {
		GLint value = 8192;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &value);
		cached = std::max(64, static_cast<int>(value));
	}
	return cached;
}

GLuint compileShader(GLenum type, const char* src) {
	GLuint s = glCreateShader(type);
	glShaderSource(s, 1, &src, nullptr);
	glCompileShader(s);
	GLint ok = 0;
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[512];
		glGetShaderInfoLog(s, sizeof(log), nullptr, log);
		spdlog::error("[rigCompositor] shader compile: {}", log);
		glDeleteShader(s);
		return 0;
	}
	return s;
}

#if defined(RIGKIT_GLES)
const char* kBlendVert = R"GLSL(
#version 100
attribute vec2 aPos;
attribute vec2 aUV;
varying vec2 vUV;
uniform vec4 uRect;
uniform mat4 uMVP;
void main() {
	vUV = aUV;
	vec2 p = uRect.xy + aPos * uRect.zw;
	gl_Position = uMVP * vec4(p, 0.0, 1.0);
}
)GLSL";

const char* kBlendFrag = R"GLSL(
#version 100
precision mediump float;
uniform sampler2D tex0;
uniform sampler2D maskTex;
uniform sampler2D backdropTex;
uniform vec2 backdropSize;
uniform int blendMode;
uniform int useMask;
varying vec2 vUV;

float lum(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }
vec3 clipColor(vec3 c) {
	float l = lum(c);
	float n = min(min(c.r, c.g), c.b);
	float x = max(max(c.r, c.g), c.b);
	if (n < 0.0) c = l + (((c - l) * l) / (l - n + 1e-6));
	if (x > 1.0) c = l + (((c - l) * (1.0 - l)) / (x - l + 1e-6));
	return c;
}
vec3 setLum(vec3 c, float l) { return clipColor(c + (l - lum(c))); }
float sat(vec3 c) { return max(max(c.r, c.g), c.b) - min(min(c.r, c.g), c.b); }
vec3 setSat(vec3 c, float s) {
	float mn = min(min(c.r, c.g), c.b);
	float mx = max(max(c.r, c.g), c.b);
	if (mx > mn) return (c - mn) * (s / (mx - mn));
	return vec3(0.0);
}
float softLightD(float cb) {
	if (cb <= 0.25) return ((16.0 * cb - 12.0) * cb + 4.0) * cb;
	return sqrt(cb);
}
float blendChannel(float cb, float cs, int mode) {
	if (mode == 1) return cb * cs;
	if (mode == 2) return cb + cs - cb * cs;
	if (mode == 3) return (cb <= 0.5) ? (2.0 * cb * cs) : (1.0 - 2.0 * (1.0 - cb) * (1.0 - cs));
	if (mode == 4) return min(cb, cs);
	if (mode == 5) return max(cb, cs);
	if (mode == 6) {
		if (cb == 0.0) return 0.0;
		if (cs == 1.0) return 1.0;
		return min(1.0, cb / (1.0 - cs));
	}
	if (mode == 7) {
		if (cb == 1.0) return 1.0;
		if (cs == 0.0) return 0.0;
		return 1.0 - min(1.0, (1.0 - cb) / cs);
	}
	if (mode == 8) return (cs <= 0.5) ? (cb * 2.0 * cs) : (cb + (2.0 * cs - 1.0) - cb * (2.0 * cs - 1.0));
	if (mode == 9) {
		if (cs <= 0.5) return cb - (1.0 - 2.0 * cs) * cb * (1.0 - cb);
		return cb + (2.0 * cs - 1.0) * (softLightD(cb) - cb);
	}
	if (mode == 10) return abs(cb - cs);
	if (mode == 11) return cb + cs - 2.0 * cb * cs;
	if (mode == 17) return max(cb - cs, 0.0);
	return cs;
}
vec3 blendFn(vec3 cb, vec3 cs, int mode) {
	if (mode == 12) return setLum(setSat(cs, sat(cb)), lum(cb));
	if (mode == 13) return setLum(setSat(cb, sat(cs)), lum(cb));
	if (mode == 14) return setLum(cs, lum(cb));
	if (mode == 15) return setLum(cb, lum(cs));
	if (mode == 0 || mode == 18) return cs;
	return vec3(blendChannel(cb.r, cs.r, mode), blendChannel(cb.g, cs.g, mode), blendChannel(cb.b, cs.b, mode));
}
void main() {
	vec4 src = texture2D(tex0, vUV);
	float maskA = 1.0;
	if (useMask != 0) maskA = texture2D(maskTex, vUV).a;
	float as = clamp(src.a * maskA, 0.0, 1.0);
	vec3 Cs = src.rgb;
	vec2 bUV = gl_FragCoord.xy / max(backdropSize, vec2(1.0));
	vec4 dst = texture2D(backdropTex, bUV);
	float ab = clamp(dst.a, 0.0, 1.0);
	vec3 Cb = dst.rgb;
	if (blendMode == 18) { gl_FragColor = vec4(Cs, as); return; }
	if (blendMode == 16) {
		vec3 co = as * Cs + ab * Cb;
		float ao = min(as + ab, 1.0);
		gl_FragColor = vec4(co / max(ao, 1e-6), ao);
		return;
	}
	vec3 Bcol = blendFn(Cb, Cs, blendMode);
	vec3 Cr = (1.0 - ab) * Cs + ab * Bcol;
	float ao = as + ab * (1.0 - as);
	vec3 Co = (as * Cr + (1.0 - as) * ab * Cb) / max(ao, 1e-6);
	gl_FragColor = vec4(Co, ao);
}
)GLSL";
#else
const char* kBlendVert = R"GLSL(
#version 150
in vec2 aPos;
in vec2 aUV;
out vec2 vUV;
uniform vec4 uRect;
uniform mat4 uMVP;
void main() {
	vUV = aUV;
	vec2 p = uRect.xy + aPos * uRect.zw;
	gl_Position = uMVP * vec4(p, 0.0, 1.0);
}
)GLSL";

const char* kBlendFrag = R"GLSL(
#version 150
uniform sampler2D tex0;
uniform sampler2D maskTex;
uniform sampler2D backdropTex;
uniform vec2 backdropSize;
uniform int blendMode;
uniform int useMask;
in vec2 vUV;
out vec4 outputColor;

float lum(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }
vec3 clipColor(vec3 c) {
	float l = lum(c);
	float n = min(min(c.r, c.g), c.b);
	float x = max(max(c.r, c.g), c.b);
	if (n < 0.0) c = l + (((c - l) * l) / (l - n + 1e-6));
	if (x > 1.0) c = l + (((c - l) * (1.0 - l)) / (x - l + 1e-6));
	return c;
}
vec3 setLum(vec3 c, float l) { return clipColor(c + (l - lum(c))); }
float sat(vec3 c) { return max(max(c.r, c.g), c.b) - min(min(c.r, c.g), c.b); }
vec3 setSat(vec3 c, float s) {
	float mn = min(min(c.r, c.g), c.b);
	float mx = max(max(c.r, c.g), c.b);
	if (mx > mn) return (c - mn) * (s / (mx - mn));
	return vec3(0.0);
}
float softLightD(float cb) {
	if (cb <= 0.25) return ((16.0 * cb - 12.0) * cb + 4.0) * cb;
	return sqrt(cb);
}
float blendChannel(float cb, float cs, int mode) {
	if (mode == 1) return cb * cs;
	if (mode == 2) return cb + cs - cb * cs;
	if (mode == 3) return (cb <= 0.5) ? (2.0 * cb * cs) : (1.0 - 2.0 * (1.0 - cb) * (1.0 - cs));
	if (mode == 4) return min(cb, cs);
	if (mode == 5) return max(cb, cs);
	if (mode == 6) {
		if (cb == 0.0) return 0.0;
		if (cs == 1.0) return 1.0;
		return min(1.0, cb / (1.0 - cs));
	}
	if (mode == 7) {
		if (cb == 1.0) return 1.0;
		if (cs == 0.0) return 0.0;
		return 1.0 - min(1.0, (1.0 - cb) / cs);
	}
	if (mode == 8) return (cs <= 0.5) ? (cb * 2.0 * cs) : (cb + (2.0 * cs - 1.0) - cb * (2.0 * cs - 1.0));
	if (mode == 9) {
		if (cs <= 0.5) return cb - (1.0 - 2.0 * cs) * cb * (1.0 - cb);
		return cb + (2.0 * cs - 1.0) * (softLightD(cb) - cb);
	}
	if (mode == 10) return abs(cb - cs);
	if (mode == 11) return cb + cs - 2.0 * cb * cs;
	if (mode == 17) return max(cb - cs, 0.0);
	return cs;
}
vec3 blendFn(vec3 cb, vec3 cs, int mode) {
	if (mode == 12) return setLum(setSat(cs, sat(cb)), lum(cb));
	if (mode == 13) return setLum(setSat(cb, sat(cs)), lum(cb));
	if (mode == 14) return setLum(cs, lum(cb));
	if (mode == 15) return setLum(cb, lum(cs));
	if (mode == 0 || mode == 18) return cs;
	return vec3(blendChannel(cb.r, cs.r, mode), blendChannel(cb.g, cs.g, mode), blendChannel(cb.b, cs.b, mode));
}
void main() {
	vec4 src = texture(tex0, vUV);
	float maskA = 1.0;
	if (useMask != 0) maskA = texture(maskTex, vUV).a;
	float as = clamp(src.a * maskA, 0.0, 1.0);
	vec3 Cs = src.rgb;
	vec2 bUV = gl_FragCoord.xy / max(backdropSize, vec2(1.0));
	vec4 dst = texture(backdropTex, bUV);
	float ab = clamp(dst.a, 0.0, 1.0);
	vec3 Cb = dst.rgb;
	if (blendMode == 18) { outputColor = vec4(Cs, as); return; }
	if (blendMode == 16) {
		vec3 co = as * Cs + ab * Cb;
		float ao = min(as + ab, 1.0);
		outputColor = vec4(co / max(ao, 1e-6), ao);
		return;
	}
	vec3 Bcol = blendFn(Cb, Cs, blendMode);
	vec3 Cr = (1.0 - ab) * Cs + ab * Bcol;
	float ao = as + ab * (1.0 - as);
	vec3 Co = (as * Cr + (1.0 - as) * ab * Cb) / max(ao, 1e-6);
	outputColor = vec4(Co, ao);
}
)GLSL";
#endif

} // namespace

Compositor::Compositor() = default;

Compositor::~Compositor() {
	clearCache();
	destroyFbo(m_backdrop);
	destroyFbo(m_whiteMask);
	if (m_program) {
		glDeleteProgram(m_program);
		m_program = 0;
	}
	if (m_resolveProgram) {
		glDeleteProgram(m_resolveProgram);
		m_resolveProgram = 0;
	}
	if (m_quadVbo) {
		glDeleteBuffers(1, &m_quadVbo);
		m_quadVbo = 0;
	}
	if (m_quadVao) {
		glDeleteVertexArrays(1, &m_quadVao);
		m_quadVao = 0;
	}
}

void Compositor::setCanvasSize(int width, int height) {
	const glm::vec2 next(static_cast<float>(width), static_cast<float>(height));
	if (next != m_canvasSize) {
		m_canvasSize = next;
		clearCache();
	}
}

void Compositor::setBakeScale(float scale) {
	const float next = std::max(0.001f, scale);
	if (next != m_bakeScale) {
		m_bakeScale = next;
		clearCache();
	}
}

void Compositor::setSamples(int samples) {
	if (samples != m_samples) {
		m_samples = samples;
		clearCache();
	}
}

int Compositor::effectiveSamples(const ecs::CCompositePass& pass) const {
	int n = pass.samples;
	if (n < 0) {
		n = m_samples;
	}
	if (n < 0) {
		if (auto* engine = RigKitEngine::getEngine(); engine && engine->getApp()) {
			n = engine->getApp()->window().samples;
		} else {
			n = 0;
		}
	}
	return n < 0 ? 0 : n;
}

void Compositor::clearCache() {
	for (auto& [key, cache] : m_cache) {
		(void)key;
		destroyFbo(cache.color);
		destroyFbo(cache.mask);
		destroyFbo(cache.resolved);
	}
	m_cache.clear();
}

void Compositor::destroyFbo(PassFbo& fbo) {
	if (fbo.color) {
		glDeleteTextures(1, &fbo.color);
		fbo.color = 0;
	}
	if (fbo.colorRbo) {
		glDeleteRenderbuffers(1, &fbo.colorRbo);
		fbo.colorRbo = 0;
	}
	if (fbo.resolveFbo) {
		glDeleteFramebuffers(1, &fbo.resolveFbo);
		fbo.resolveFbo = 0;
	}
	if (fbo.fbo) {
		glDeleteFramebuffers(1, &fbo.fbo);
		fbo.fbo = 0;
	}
	fbo.width = 0;
	fbo.height = 0;
	fbo.samples = 1;
	fbo.resolveDirty = false;
}

void Compositor::resolveFbo(PassFbo& fbo) {
	if (!fbo.resolveDirty || fbo.samples <= 1) {
		return;
	}
	if (fbo.resolveFbo) {
		GLint prev = 0;
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev);
		msaa::blitResolve(fbo.fbo, fbo.resolveFbo, fbo.width, fbo.height);
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev));
	}
	fbo.resolveDirty = false;
}

bool Compositor::ensureFbo(PassFbo& fbo, int width, int height, int samples) {
	if (width <= 0 || height <= 0) {
		return false;
	}
	const int want = samples;
	int applied = msaa::clampSamples(want);
	if (want > 1 && applied <= 1) {
		spdlog::warn("[rigCompositor] MSAA {} requested; no GLES multisample+resolve, using 1",
					 want);
	}
	if (fbo.fbo && fbo.width == width && fbo.height == height && fbo.samples == applied) {
		return true;
	}
	destroyFbo(fbo);

	GLint prevFbo = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

	auto buildSimple = [&]() {
		destroyFbo(fbo);
		msaa::makeColorTexture(fbo.color, width, height, true);
		glGenFramebuffers(1, &fbo.fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo.fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbo.color, 0);
		fbo.samples = 1;
		return msaa::fboComplete();
	};

	bool ok = false;
	if (applied > 1 && msaa::canBlit()) {
		glGenFramebuffers(1, &fbo.fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo.fbo);
		glGenRenderbuffers(1, &fbo.colorRbo);
		glBindRenderbuffer(GL_RENDERBUFFER, fbo.colorRbo);
		msaa::storeColor(applied, width, height);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
								  fbo.colorRbo);
		ok = msaa::fboComplete();
		if (ok) {
			glGenFramebuffers(1, &fbo.resolveFbo);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo.resolveFbo);
			msaa::makeColorTexture(fbo.color, width, height, true);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbo.color,
								   0);
			ok = msaa::fboComplete();
		}
		if (ok) {
			fbo.samples = applied;
		}
	} else if (applied > 1 && msaa::canExtToTexture()) {
#if defined(RIGKIT_GLES)
		msaa::makeColorTexture(fbo.color, width, height, true);
		glGenFramebuffers(1, &fbo.fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo.fbo);
		msaa::attachColorExt(fbo.color, applied);
		ok = msaa::fboComplete();
		if (ok) {
			fbo.samples = applied;
		}
#endif
	}

	if (!ok && !buildSimple()) {
		spdlog::error("[rigCompositor] incomplete FBO {}x{}", width, height);
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
		glBindTexture(GL_TEXTURE_2D, 0);
		destroyFbo(fbo);
		return false;
	}
	if (!ok && want > 1) {
		spdlog::warn("[rigCompositor] MSAA {} failed completeness; using 1", want);
	}

	glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
	glBindTexture(GL_TEXTURE_2D, 0);
	fbo.width = width;
	fbo.height = height;
	return true;
}

bool Compositor::ensurePassFbos(PassCache& cache, int width, int height, bool needMask,
								int samples) {
	if (!ensureFbo(cache.color, width, height, samples)) {
		return false;
	}
	if (needMask) {
		if (!ensureFbo(cache.mask, width, height, samples)) {
			return false;
		}
		if (!ensureFbo(cache.resolved, width, height, 1)) {
			return false;
		}
	}
	return true;
}

bool Compositor::ensureBackdrop(int width, int height) {
	return ensureFbo(m_backdrop, width, height, 1);
}

void Compositor::captureBackdrop(int width, int height) {
	if (!ensureBackdrop(width, height)) {
		return;
	}
	if (m_boundSamples > 1 && msaa::canBlit()) {
		GLint prev = 0;
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev);
		msaa::blitResolve(static_cast<GLuint>(prev), m_backdrop.fbo, width, height);
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev));
		return;
	}
	glBindTexture(GL_TEXTURE_2D, m_backdrop.color);
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
	glBindTexture(GL_TEXTURE_2D, 0);
}

void Compositor::beginFbo(PassFbo& fbo) {
	FboBind prev;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev.fbo);
	glGetIntegerv(GL_VIEWPORT, prev.viewport);
	prev.samples = m_boundSamples;
	m_fboStack.push_back(prev);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo.fbo);
	glViewport(0, 0, fbo.width, fbo.height);
	m_boundSamples = fbo.samples;
}

void Compositor::endFbo() {
	if (m_fboStack.empty()) {
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		m_boundSamples = 1;
		return;
	}
	const FboBind prev = m_fboStack.back();
	m_fboStack.pop_back();
	glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev.fbo));
	glViewport(prev.viewport[0], prev.viewport[1], prev.viewport[2], prev.viewport[3]);
	m_boundSamples = prev.samples;
}

void Compositor::ensureBlendShader() {
	if (m_shaderReady) {
		return;
	}

	GLuint vs = compileShader(GL_VERTEX_SHADER, kBlendVert);
	GLuint fs = compileShader(GL_FRAGMENT_SHADER, kBlendFrag);
	if (vs && fs) {
		m_program = glCreateProgram();
		glAttachShader(m_program, vs);
		glAttachShader(m_program, fs);
		glBindAttribLocation(m_program, 0, "aPos");
		glBindAttribLocation(m_program, 1, "aUV");
		glLinkProgram(m_program);
		GLint ok = 0;
		glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
		if (!ok) {
			char log[512];
			glGetProgramInfoLog(m_program, sizeof(log), nullptr, log);
			spdlog::error("[rigCompositor] shader link: {}", log);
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

	if (!m_quadVao) {
		glGenVertexArrays(1, &m_quadVao);
		glGenBuffers(1, &m_quadVbo);
		const float verts[] = {
			// pos   uv
			0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 1.f, 0.f, 1.f, 1.f, 1.f, 1.f,
			0.f, 0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f, 1.f, 0.f, 1.f,
		};
		glBindVertexArray(m_quadVao);
		glBindBuffer(GL_ARRAY_BUFFER, m_quadVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
							  reinterpret_cast<void*>(0));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
							  reinterpret_cast<void*>(2 * sizeof(float)));
		glBindVertexArray(0);
	}

	if (!m_whiteMask.fbo) {
		ensureFbo(m_whiteMask, 1, 1, 1);
		beginFbo(m_whiteMask);
		glClearColor(1.f, 1.f, 1.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		endFbo();
	}

	m_shaderReady = (m_program != 0);
	if (!m_shaderReady) {
		spdlog::error("[rigCompositor] failed to build SVG blend shader");
	}
}

void Compositor::blitPass(const PassCache& cache, const ecs::CCompositePass& pass, bool needMask,
						  const glm::vec2& canvas) {
	ensureBlendShader();
	if (!m_program) {
		return;
	}

	GLint viewport[4] = {0, 0, 0, 0};
	glGetIntegerv(GL_VIEWPORT, viewport);
	const int vw = std::max(1, viewport[2]);
	const int vh = std::max(1, viewport[3]);
	captureBackdrop(vw, vh);

	glDisable(GL_BLEND);
	glUseProgram(m_program);

	glActiveTexture(GL_TEXTURE0);
	const unsigned int srcTex =
		(needMask && cache.resolved.color) ? cache.resolved.color : cache.color.color;
	glBindTexture(GL_TEXTURE_2D, srcTex);
	glUniform1i(glGetUniformLocation(m_program, "tex0"), 0);

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, m_whiteMask.color);
	glUniform1i(glGetUniformLocation(m_program, "maskTex"), 1);

	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, m_backdrop.color);
	glUniform1i(glGetUniformLocation(m_program, "backdropTex"), 2);

	glUniform2f(glGetUniformLocation(m_program, "backdropSize"), static_cast<float>(vw),
				static_cast<float>(vh));
	glUniform1i(glGetUniformLocation(m_program, "blendMode"), pass.blendMode);
	glUniform1i(glGetUniformLocation(m_program, "useMask"), 0);

	// Canvas units, origin top-left (Y down) — same as SolidFillDrawer.
	const float L = 0.f, R = canvas.x, B = canvas.y, T = 0.f;
	const float ortho[16] = {
		2.f / (R - L),		0, 0,	0, 0, 2.f / (T - B), 0, 0, 0, 0, -1.f, 0, -(R + L) / (R - L),
		-(T + B) / (T - B), 0, 1.f,
	};
	glUniformMatrix4fv(glGetUniformLocation(m_program, "uMVP"), 1, GL_FALSE, ortho);
	glUniform4f(glGetUniformLocation(m_program, "uRect"), 0.f, 0.f, canvas.x, canvas.y);

	glBindVertexArray(m_quadVao);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);

	glUseProgram(0);
	glActiveTexture(GL_TEXTURE0);
	glEnable(GL_BLEND);
}

void Compositor::ensureResolveShader() {
	if (m_resolveReady) {
		return;
	}
	ensureBlendShader(); // also builds the shared fullscreen quad

#if defined(RIGKIT_GLES)
	const char* vert = R"GLSL(
#version 100
attribute vec2 aPos;
attribute vec2 aUV;
varying vec2 vUV;
void main() {
	vUV = aUV;
	gl_Position = vec4(aPos * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
	const char* frag = R"GLSL(
#version 100
precision mediump float;
uniform sampler2D tex0;
uniform sampler2D maskTex;
uniform int invertMask;
varying vec2 vUV;
void main() {
	vec4 src = texture2D(tex0, vUV);
	float m = texture2D(maskTex, vUV).a;
	if (invertMask != 0) m = 1.0 - m;
	gl_FragColor = vec4(src.rgb, src.a * m);
}
)GLSL";
#else
	const char* vert = R"GLSL(
#version 150
in vec2 aPos;
in vec2 aUV;
out vec2 vUV;
void main() {
	vUV = aUV;
	gl_Position = vec4(aPos * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
	const char* frag = R"GLSL(
#version 150
uniform sampler2D tex0;
uniform sampler2D maskTex;
uniform int invertMask;
in vec2 vUV;
out vec4 outColor;
void main() {
	vec4 src = texture(tex0, vUV);
	float m = texture(maskTex, vUV).a;
	if (invertMask != 0) m = 1.0 - m;
	outColor = vec4(src.rgb, src.a * m);
}
)GLSL";
#endif

	GLuint vs = compileShader(GL_VERTEX_SHADER, vert);
	GLuint fs = compileShader(GL_FRAGMENT_SHADER, frag);
	if (vs && fs) {
		m_resolveProgram = glCreateProgram();
		glAttachShader(m_resolveProgram, vs);
		glAttachShader(m_resolveProgram, fs);
		glBindAttribLocation(m_resolveProgram, 0, "aPos");
		glBindAttribLocation(m_resolveProgram, 1, "aUV");
		glLinkProgram(m_resolveProgram);
		GLint ok = 0;
		glGetProgramiv(m_resolveProgram, GL_LINK_STATUS, &ok);
		if (!ok) {
			char log[512];
			glGetProgramInfoLog(m_resolveProgram, sizeof(log), nullptr, log);
			spdlog::error("[rigCompositor] resolve link: {}", log);
			glDeleteProgram(m_resolveProgram);
			m_resolveProgram = 0;
		}
	}
	if (vs) {
		glDeleteShader(vs);
	}
	if (fs) {
		glDeleteShader(fs);
	}
	m_resolveReady = (m_resolveProgram != 0);
}

void Compositor::resolveMask(PassCache& cache, bool invertMask) {
	ensureResolveShader();
	if (!m_resolveProgram || !cache.resolved.fbo) {
		return;
	}
	beginFbo(cache.resolved);
	glDisable(GL_BLEND);
	glUseProgram(m_resolveProgram);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, cache.color.color);
	glUniform1i(glGetUniformLocation(m_resolveProgram, "tex0"), 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, cache.mask.color);
	glUniform1i(glGetUniformLocation(m_resolveProgram, "maskTex"), 1);
	glUniform1i(glGetUniformLocation(m_resolveProgram, "invertMask"), invertMask ? 1 : 0);
	glBindVertexArray(m_quadVao);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);
	glUseProgram(0);
	glActiveTexture(GL_TEXTURE0);
	endFbo();
	glEnable(GL_BLEND);
}

bool Compositor::bake(entt::entity key, ecs::CCompositePass& pass, const DrawFn& drawColor,
					  const DrawFn& drawMask) {
	if (!drawColor) {
		return false;
	}
	if (m_passDepth >= kMaxPassDepth) {
		spdlog::error("[rigCompositor] composite nest exceeds {}", kMaxPassDepth);
		return false;
	}
	struct DepthGuard {
		int& depth;
		explicit DepthGuard(int& d) : depth(d) { ++depth; }
		~DepthGuard() { --depth; }
	};
	DepthGuard guard(m_passDepth);
	const glm::vec2 canvas = m_canvasSize;
	if (canvas.x <= 0.f || canvas.y <= 0.f) {
		return false;
	}

	float scale = std::max(0.001f, m_bakeScale);
	const float maxTex = static_cast<float>(maxGlTextureSize());
	const float maxDim = std::max(canvas.x, canvas.y);
	if (maxDim > 0.f) {
		scale = std::min(scale, maxTex / maxDim);
	}

	const int bw = static_cast<int>(std::ceil(canvas.x * scale));
	const int bh = static_cast<int>(std::ceil(canvas.y * scale));
	PassCache& cache = m_cache[key];
	const bool needMask = pass.maskSource != static_cast<int>(ecs::CompositeMaskSource::None);
	const int samples = effectiveSamples(pass);
	const int applied = msaa::clampSamples(samples);

	const bool reallocated = !cache.color.fbo || cache.color.width != bw ||
							 cache.color.height != bh || cache.color.samples != applied;
	if (!ensurePassFbos(cache, bw, bh, needMask, samples)) {
		return false;
	}

	if (pass.dirty || reallocated) {
		beginFbo(cache.color);
		glClearColor(0.f, 0.f, 0.f, 0.f);
		glClear(GL_COLOR_BUFFER_BIT);
		drawColor();
		cache.color.resolveDirty = cache.color.samples > 1;
		resolveFbo(cache.color);
		endFbo();

		if (needMask) {
			beginFbo(cache.mask);
			glClearColor(0.f, 0.f, 0.f, 0.f);
			glClear(GL_COLOR_BUFFER_BIT);
			if (drawMask) {
				drawMask();
			} else {
				glClearColor(1.f, 1.f, 1.f, 1.f);
				glClear(GL_COLOR_BUFFER_BIT);
			}
			cache.mask.resolveDirty = cache.mask.samples > 1;
			resolveFbo(cache.mask);
			endFbo();
			resolveMask(cache, pass.invertMask);
		}
		pass.dirty = false;
	}
	return true;
}

void Compositor::composite(entt::entity key, ecs::CCompositePass& pass, const DrawFn& drawColor,
						   const DrawFn& drawMask) {
	if (!bake(key, pass, drawColor, drawMask)) {
		return;
	}
	const bool needMask = pass.maskSource != static_cast<int>(ecs::CompositeMaskSource::None);
	blitPass(m_cache[key], pass, needMask, m_canvasSize);
}

unsigned int Compositor::presentTexture(entt::entity key) const {
	const auto it = m_cache.find(key);
	if (it == m_cache.end()) {
		return 0;
	}
	if (it->second.resolved.color) {
		return it->second.resolved.color;
	}
	return it->second.color.color;
}

unsigned int Compositor::colorTexture(entt::entity key) const {
	const auto it = m_cache.find(key);
	if (it == m_cache.end()) {
		return 0;
	}
	return it->second.color.color;
}

} // namespace compositor
} // namespace rigkit
