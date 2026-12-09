#include "app.h"

#include "rendering/U_gladGlfw.h"
#include "core/RigKitEngine.h"
#include "core/pack/MPack.h"
#include "ecs/MEcs.h"
#include "packs/rigComponent/src/rigComponent.h"
#include "packs/rigCompositor/src/rigCompositor.h"
#include "packs/rigPlotComponent/src/rigPlotComponent.h"
#include "packs/rigProject/src/rigProject.h"

#include <cmath>
#include <vector>

namespace {

constexpr float kCanvas = 800.f;
constexpr float kTwoPi = 6.2831853f;

std::vector<glm::vec2> rectPoly(float x, float y, float w, float h) {
	return {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
}

std::vector<glm::vec2> circlePoly(float cx, float cy, float r, int n = 48) {
	std::vector<glm::vec2> poly;
	poly.reserve(static_cast<size_t>(n));
	for (int i = 0; i < n; ++i) {
		const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(n);
		poly.push_back({cx + std::cos(a) * r, cy + std::sin(a) * r});
	}
	return poly;
}

} // namespace

void CompositorApp::setup() {
	m_engine->setClearColor(0.07f, 0.07f, 0.09f, 1.0f);

	auto* packs = m_engine->getPackManager();
	if (!packs) {
		return;
	}
	packs->registerPack<rigkit::rigComponent>();
	packs->registerPack<rigkit::rigProject>();
	packs->registerPack<rigkit::rigPlotComponent>();
	packs->registerPack<rigkit::rigCompositor>();
	packs->initAll();
	packs->setupAll();

	auto* ecs = m_engine->getECSManager();
	if (!ecs) {
		return;
	}

	m_stripes = ecs->createEntity("stripes");
	rigkit::ecs::CCompositePass stripes;
	stripes.maskSource = static_cast<int>(rigkit::ecs::CompositeMaskSource::PathIndex);
	stripes.blendMode = static_cast<int>(rigkit::ecs::BlendMode::Normal);
	stripes.dirty = true;
	ecs->addComponent<rigkit::ecs::CCompositePass>(m_stripes, stripes);

	m_bakeGroup = ecs->createEntity("multiply-bake");
	rigkit::ecs::CCompositePass bake;
	bake.maskSource = static_cast<int>(rigkit::ecs::CompositeMaskSource::None);
	bake.blendMode = static_cast<int>(rigkit::ecs::BlendMode::Multiply);
	bake.dirty = true;
	ecs->addComponent<rigkit::ecs::CCompositePass>(m_bakeGroup, bake);

	m_compositor = std::make_unique<rigkit::compositor::Compositor>();
	m_drawer = std::make_unique<rigkit::compositor::SolidFillDrawer>();
	m_compositor->setEngine(m_engine);
	m_compositor->setCanvasSize(static_cast<int>(kCanvas), static_cast<int>(kCanvas));
}

void CompositorApp::update(float dt) {
	m_time += dt;
	const float t = m_time * 0.6f;
	// Phase so t=0 is centered (README / first-frame pose).
	m_maskX = kCanvas * 0.5f + std::cos(t + 1.5707963f) * kCanvas * 0.25f;
	m_maskY = kCanvas * 0.5f + std::sin(t * 1.3f) * kCanvas * 0.25f;

	if (auto* ecs = m_engine->getECSManager()) {
		if (ecs->hasComponent<rigkit::ecs::CCompositePass>(m_stripes)) {
			rigkit::ecs::markCompositePassDirty(ecs->registry(), m_stripes);
		}
	}

	if (GLFWwindow* win = m_engine->getWindow()) {
		const bool down = glfwGetKey(win, GLFW_KEY_M) == GLFW_PRESS;
		if (down && !m_mWasDown) {
			m_enabled = !m_enabled;
		}
		m_mWasDown = down;
	}
}

void CompositorApp::drawChecker() {
	const int cells = 10;
	const float cell = kCanvas / static_cast<float>(cells);
	for (int y = 0; y < cells; ++y) {
		for (int x = 0; x < cells; ++x) {
			const bool odd = ((x + y) % 2) != 0;
			const glm::vec4 c =
				odd ? glm::vec4(0.24f, 0.24f, 0.28f, 1.f) : glm::vec4(0.15f, 0.15f, 0.19f, 1.f);
			m_drawer->fillPolygon(rectPoly(x * cell, y * cell, cell, cell), c);
		}
	}
}

void CompositorApp::drawStripes() {
	const int bars = 12;
	const float bar = kCanvas / static_cast<float>(bars);
	for (int i = 0; i < bars; ++i) {
		const glm::vec4 c =
			(i % 2) ? glm::vec4(0.94f, 0.47f, 0.24f, 1.f) : glm::vec4(0.27f, 0.67f, 0.94f, 1.f);
		m_drawer->fillPolygon(rectPoly(i * bar, 0.f, bar, kCanvas), c);
	}
}

void CompositorApp::drawBakeGroup() {
	m_drawer->fillPolygon(
		rectPoly(kCanvas * 0.15f, kCanvas * 0.35f, kCanvas * 0.7f, kCanvas * 0.3f),
		{1.f, 0.31f, 0.63f, 0.86f});
	m_drawer->fillPolygon(circlePoly(kCanvas * 0.5f, kCanvas * 0.5f, kCanvas * 0.16f),
						  {0.31f, 0.86f, 0.47f, 0.78f});
}

void CompositorApp::drawMaskCircle() {
	m_drawer->fillPolygon(circlePoly(m_maskX, m_maskY, kCanvas * 0.22f), {1.f, 1.f, 1.f, 1.f});
}

void CompositorApp::drawRaw() {
	drawChecker();
	drawStripes();
	drawBakeGroup();
}

void CompositorApp::draw() {
	if (!m_compositor || !m_drawer) {
		return;
	}

	auto* ecs = m_engine->getECSManager();
	if (!ecs) {
		return;
	}

	m_compositor->setCanvasSize(static_cast<int>(kCanvas), static_cast<int>(kCanvas));
	m_drawer->begin(kCanvas, kCanvas);

	if (!m_enabled) {
		drawRaw();
		m_drawer->end();
		return;
	}

	drawChecker();

	auto& stripes = ecs->getComponent<rigkit::ecs::CCompositePass>(m_stripes);
	auto& bake = ecs->getComponent<rigkit::ecs::CCompositePass>(m_bakeGroup);

	m_compositor->composite(
		m_stripes, stripes,
		[&] {
			m_drawer->begin(kCanvas, kCanvas);
			drawStripes();
			m_compositor->composite(m_bakeGroup, bake, [&] {
				m_drawer->begin(kCanvas, kCanvas);
				drawBakeGroup();
			});
		},
		[&] {
			m_drawer->begin(kCanvas, kCanvas);
			drawMaskCircle();
		});

	m_drawer->end();
}

void CompositorApp::exit() {
	m_drawer.reset();
	m_compositor.reset();
}
