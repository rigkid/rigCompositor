#include "VectorSceneRenderer.h"

#include "CImages.h"
#include "CPlotLayer.h"
#include "TextOutlineOps.h"
#include "ecs/MEcs.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace rigkit {
namespace compositor {
namespace {

constexpr uint64_t kFnvOffset = 14695981039346656037ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;

constexpr glm::vec4 kOutlineCol{70.f / 255.f, 90.f / 255.f, 140.f / 255.f, 1.f};
constexpr glm::vec4 kMaskOutlineCol{90.f / 255.f, 200.f / 255.f, 1.f, 160.f / 255.f};
constexpr glm::vec4 kMissingFillCol{200.f / 255.f, 200.f / 255.f, 200.f / 255.f, 90.f / 255.f};
constexpr glm::vec4 kMissingEdgeCol{140.f / 255.f, 140.f / 255.f, 150.f / 255.f, 200.f / 255.f};

const entt::entity kSceneFboKey = static_cast<entt::entity>(0x7ffffeffu);

inline void hashBytes(uint64_t& h, const void* data, size_t n) {
	const auto* p = static_cast<const uint8_t*>(data);
	for (size_t i = 0; i < n; ++i) {
		h ^= static_cast<uint64_t>(p[i]);
		h *= kFnvPrime;
	}
}

inline void hashU32(uint64_t& h, uint32_t v) {
	hashBytes(h, &v, sizeof(v));
}

inline void hashU64(uint64_t& h, uint64_t v) {
	hashBytes(h, &v, sizeof(v));
}

inline void hashFloat(uint64_t& h, float v) {
	if (v == 0.f) {
		v = 0.f;
	}
	uint32_t bits = 0;
	std::memcpy(&bits, &v, sizeof(bits));
	hashU32(h, bits);
}

inline void hashVec2(uint64_t& h, const glm::vec2& v) {
	hashFloat(h, v.x);
	hashFloat(h, v.y);
}

inline void hashVec4(uint64_t& h, const glm::vec4& v) {
	hashFloat(h, v.x);
	hashFloat(h, v.y);
	hashFloat(h, v.z);
	hashFloat(h, v.w);
}

inline void hashString(uint64_t& h, const std::string& s) {
	hashU64(h, static_cast<uint64_t>(s.size()));
	if (!s.empty()) {
		hashBytes(h, s.data(), s.size());
	}
}

glm::vec4 presentFill(const glm::vec4& c) {
	glm::vec4 out = c;
	if (out.a < 1e-3f) {
		out.a = 1.f;
	}
	return out;
}

uint64_t hashTextItemKey(const ecs::TextItem& item, const std::string& fontPath) {
	uint64_t h = kFnvOffset;
	hashString(h, fontPath);
	hashString(h, item.text);
	hashFloat(h, item.size);
	hashVec2(h, item.baseline);
	hashFloat(h, item.tracking);
	hashFloat(h, item.startOffset);
	hashU32(h, static_cast<uint32_t>(item.anchor));
	hashU32(h, static_cast<uint32_t>(item.writingMode));
	return h;
}

} // namespace

float VectorSceneRenderer::quantizeBakeScale(float pixelsPerMm, float paperW, float paperH) {
	// Cap backing FBO at 2048px on the long edge (Pi/GLES2 VRAM friendly) while
	// keeping crisp supersampling when zoomed in.
	constexpr float kMaxLongEdgePx = 2048.f;
	const float maxDim = std::max(1.f, std::max(paperW, paperH));
	const float maxScale = std::max(0.5f, kMaxLongEdgePx / maxDim);
	const float desired = std::clamp(pixelsPerMm, 1.f, maxScale);
	// Power-of-sqrt(2) LOD buckets prevent re-baking on every micro-zoom wheel tick.
	const float step = std::round(std::log2(desired) * 2.f) * 0.5f;
	return std::clamp(std::pow(2.f, step), 1.f, maxScale);
}

void VectorSceneRenderer::clearCache() {
	m_layerCompositor.clearCache();
	m_sceneCompositor.clearCache();
	m_meshCache.clear();
	m_layerHashes.clear();
	m_textCache.clear();
	m_lastSceneHash = 0;
	m_hasSceneHash = false;
}

unsigned int VectorSceneRenderer::textureId() const {
	return m_sceneCompositor.presentTexture(kSceneFboKey);
}

const ecs::CPaths& VectorSceneRenderer::cachedShapedText(const ecs::TextItem& item,
														 const std::string& fontPath,
														 uint64_t key) {
	auto it = m_textCache.find(key);
	if (it != m_textCache.end()) {
		it->second.lastGen = m_frameGen;
		return it->second.shaped;
	}
	auto& entry = m_textCache[key];
	entry.lastGen = m_frameGen;
	entry.shaped = ecs::CPaths{};
	if (!fontPath.empty() && !item.text.empty()) {
		pathEdit::shapeText(fontPath, item, entry.shaped);
	}
	return entry.shaped;
}

void VectorSceneRenderer::drawContoursRibbon(const std::vector<std::vector<glm::vec2>>& contours,
											 float widthMm, const glm::vec4& rgba) {
	for (const auto& poly : contours) {
		if (poly.size() < 2) {
			continue;
		}
		const bool closed = poly.size() >= 4 && glm::length(poly.front() - poly.back()) < 1e-5f;
		if (closed) {
			std::vector<glm::vec2> trimmed(poly.begin(), poly.end() - 1);
			m_fill.fillPolylineRibbon(trimmed, true, widthMm, rgba);
		} else {
			m_fill.fillPolylineRibbon(poly, false, widthMm, rgba);
		}
	}
}

bool VectorSceneRenderer::ensureMaskedLayer(MEcs& ecs, entt::entity layerEntity, int bakeW,
											int bakeH, float bakeScale, float tolMm,
											const Options& opts) {
	auto& reg = ecs.registry();
	if (!reg.all_of<ecs::CCompositePass, ecs::CPaths, ecs::CPlotLayer>(layerEntity)) {
		return false;
	}
	auto& pass = reg.get<ecs::CCompositePass>(layerEntity);
	if (pass.maskSource == static_cast<int>(ecs::CompositeMaskSource::None)) {
		return false;
	}
	const auto& bag = reg.get<ecs::CPaths>(layerEntity);
	const auto& layer = reg.get<ecs::CPlotLayer>(layerEntity);
	const int maskIdx = pass.maskPathIndex;

	uint64_t compHash = kFnvOffset;
	hashU32(compHash, static_cast<uint32_t>(bakeW));
	hashU32(compHash, static_cast<uint32_t>(bakeH));
	hashFloat(compHash, bakeScale);
	hashFloat(compHash, tolMm);
	hashU32(compHash, static_cast<uint32_t>(pass.maskSource));
	hashU32(compHash, static_cast<uint32_t>(pass.maskPathIndex));
	hashU32(compHash, pass.invertMask ? 1u : 0u);
	hashU32(compHash, static_cast<uint32_t>(pass.blendMode));
	hashVec4(compHash, layer.color);
	hashU64(compHash, static_cast<uint64_t>(bag.paths.size()));

	std::vector<uint64_t> pathKeys(bag.paths.size(), 0ull);
	for (size_t pi = 0; pi < bag.paths.size(); ++pi) {
		if (bag.isTravel(pi)) {
			continue;
		}
		const bool isMask = (maskIdx >= 0 && static_cast<int>(pi) == maskIdx);
		const bool isFilled = bag.isFilled(pi);
		if (!isMask && !isFilled) {
			continue;
		}
		const uint64_t gk = pathEdit::VectorMeshCache::hashPathGeometry(bag.paths[pi], tolMm);
		pathKeys[pi] = gk;
		hashU64(compHash, static_cast<uint64_t>(pi));
		hashU64(compHash, gk);
		hashU32(compHash, isMask ? 1u : 0u);
		hashU32(compHash, bag.isEvenOdd(pi) ? 1u : 0u);
		if (!isMask) {
			glm::vec4 col = layer.color.a > 0.f ? layer.color : glm::vec4{0.9f, 0.8f, 0.3f, 1.f};
			if (pi < bag.pathColors.size()) {
				col = bag.pathColors[pi];
			}
			hashVec4(compHash, presentFill(col));
		}
	}

	m_layerCompositor.setEngine(opts.engine);
	m_layerCompositor.setCanvasSize(bakeW, bakeH);
	m_layerCompositor.setBakeScale(bakeScale);

	auto& entry = m_layerHashes[layerEntity];
	const bool hadTex = m_layerCompositor.presentTexture(layerEntity) != 0;
	const bool dirty = !hadTex || entry.lastGen == 0 || entry.hash != compHash || pass.dirty;
	entry.hash = compHash;
	entry.lastGen = m_frameGen;

	if (dirty) {
		pass.dirty = true;
		auto drawPaths = [&](bool maskOnly) {
			m_fill.begin(static_cast<float>(bakeW), static_cast<float>(bakeH));
			for (size_t pi = 0; pi < bag.paths.size(); ++pi) {
				if (bag.isTravel(pi)) {
					continue;
				}
				const bool isMask = (maskIdx >= 0 && static_cast<int>(pi) == maskIdx);
				if (maskOnly != isMask) {
					continue;
				}
				if (!maskOnly && !bag.isFilled(pi)) {
					continue;
				}
				glm::vec4 col =
					layer.color.a > 0.f ? layer.color : glm::vec4{0.9f, 0.8f, 0.3f, 1.f};
				if (!maskOnly && pi < bag.pathColors.size()) {
					col = bag.pathColors[pi];
				}
				col = maskOnly ? glm::vec4{1.f, 1.f, 1.f, 1.f} : presentFill(col);
				const auto rule = bag.isEvenOdd(pi) ? pathEdit::PathFillRule::EvenOdd
													: pathEdit::PathFillRule::NonZero;
				const auto& mesh = m_meshCache.fillMesh(bag.paths[pi], pathKeys[pi], tolMm, rule);
				m_fill.fillTriangles(mesh.vertices, mesh.indices, col);
			}
			m_fill.end();
		};
		Compositor::DrawFn maskFn = [&] { drawPaths(true); };
		if (!m_layerCompositor.bake(layerEntity, pass, [&] { drawPaths(false); }, maskFn)) {
			return false;
		}
	}
	return m_layerCompositor.presentTexture(layerEntity) != 0;
}

unsigned int VectorSceneRenderer::bakeTexture(MEcs& ecs, const std::vector<entt::entity>& layers,
											  float paperW, float paperH, const Options& opts) {
	const float w = paperW > 1.f ? paperW : 210.f;
	const float h = paperH > 1.f ? paperH : 297.f;
	const int bakeW = std::max(64, static_cast<int>(std::ceil(w)));
	const int bakeH = std::max(64, static_cast<int>(std::ceil(h)));
	const float tol = std::max(0.02f, opts.flattenTolMm);
	const float bakeScale = quantizeBakeScale(opts.pixelsPerMm, w, h);
	const float hairlineMm = std::max(0.15f, 1.f / std::max(0.5f, bakeScale));

	++m_frameGen;

	// Build full-scene hash and resolve masked layers before binding the scene FBO.
	uint64_t sceneHash = kFnvOffset;
	hashU32(sceneHash, static_cast<uint32_t>(bakeW));
	hashU32(sceneHash, static_cast<uint32_t>(bakeH));
	hashFloat(sceneHash, bakeScale);
	hashFloat(sceneHash, tol);
	hashU32(sceneHash, opts.outlineMode ? 1u : 0u);
	hashU64(sceneHash, static_cast<uint64_t>(layers.size()));

	struct LayerPrepared {
		entt::entity entity = entt::null;
		bool composited = false;
		unsigned int maskTex = 0;
		std::vector<uint64_t> pathGeomKeys;
		std::vector<unsigned int> imageTextures;
	};
	std::vector<LayerPrepared> prepared;
	prepared.reserve(layers.size());

	for (entt::entity e : layers) {
		if (!ecs.hasComponent<ecs::CPlotLayer>(e) || !ecs.hasComponent<ecs::CPaths>(e)) {
			continue;
		}
		const auto& layer = ecs.getComponent<ecs::CPlotLayer>(e);
		if (!layer.visible) {
			continue;
		}

		LayerPrepared lp;
		lp.entity = e;
		hashU32(sceneHash, static_cast<uint32_t>(e));
		hashVec4(sceneHash, layer.color);

		if (ecs.hasComponent<ecs::CImages>(e)) {
			const auto& images = ecs.getComponent<ecs::CImages>(e);
			lp.imageTextures.reserve(images.items.size());
			hashU64(sceneHash, static_cast<uint64_t>(images.items.size()));
			for (const auto& item : images.items) {
				const unsigned int tex =
					opts.resolveImageTexture ? opts.resolveImageTexture(item.href) : 0u;
				lp.imageTextures.push_back(tex);
				hashU32(sceneHash, tex);
				hashVec2(sceneHash, item.pos);
				hashVec2(sceneHash, item.size);
				hashFloat(sceneHash, item.opacity);
			}
		}

		const auto* pass = ecs.registry().try_get<ecs::CCompositePass>(e);
		const bool wantComp = !opts.outlineMode && pass &&
							  pass->maskSource != static_cast<int>(ecs::CompositeMaskSource::None);
		if (wantComp) {
			lp.composited = ensureMaskedLayer(ecs, e, bakeW, bakeH, bakeScale, tol, opts);
			if (lp.composited) {
				lp.maskTex = m_layerCompositor.presentTexture(e);
				hashU32(sceneHash, lp.maskTex);
				hashU64(sceneHash, m_layerHashes[e].hash);
			}
		}

		const auto& bag = ecs.getComponent<ecs::CPaths>(e);
		lp.pathGeomKeys.resize(bag.paths.size(), 0ull);
		hashU64(sceneHash, static_cast<uint64_t>(bag.paths.size()));
		for (size_t pi = 0; pi < bag.paths.size(); ++pi) {
			if (bag.isTravel(pi)) {
				continue;
			}
			const uint64_t gk = pathEdit::VectorMeshCache::hashPathGeometry(bag.paths[pi], tol);
			lp.pathGeomKeys[pi] = gk;
			hashU64(sceneHash, gk);
			hashU32(sceneHash, bag.isFilled(pi) ? 1u : 0u);
			hashU32(sceneHash, bag.isStroked(pi) ? 1u : 0u);
			hashU32(sceneHash, bag.isEvenOdd(pi) ? 1u : 0u);
			if (pi < bag.pathColors.size()) {
				hashVec4(sceneHash, bag.pathColors[pi]);
			}
			if (pi < bag.pathStrokeColors.size()) {
				hashVec4(sceneHash, bag.pathStrokeColors[pi]);
			}
			hashFloat(sceneHash, bag.strokeWidth(pi, 1.f));
			hashU32(sceneHash, static_cast<uint32_t>(bag.strokeCap(pi)));
			hashU32(sceneHash, static_cast<uint32_t>(bag.strokeJoin(pi)));
			hashFloat(sceneHash, bag.miterLimit(pi));
			if (bag.isDashed(pi)) {
				hashFloat(sceneHash, bag.dashOffset(pi));
				for (float d : bag.pathDash[pi]) {
					hashFloat(sceneHash, d);
				}
			}
		}

		if (ecs.hasComponent<ecs::CTexts>(e)) {
			const auto& texts = ecs.getComponent<ecs::CTexts>(e);
			hashU64(sceneHash, static_cast<uint64_t>(texts.items.size()));
			for (const auto& item : texts.items) {
				const std::string fontPath =
					opts.resolveFontPath ? opts.resolveFontPath(item) : item.fontPath;
				hashU64(sceneHash, hashTextItemKey(item, fontPath));
				hashVec4(sceneHash, item.rgba);
			}
		}

		prepared.push_back(std::move(lp));
	}

	m_sceneCompositor.setEngine(opts.engine);
	m_sceneCompositor.setCanvasSize(bakeW, bakeH);
	m_sceneCompositor.setBakeScale(bakeScale);

	const unsigned int existingTex = m_sceneCompositor.presentTexture(kSceneFboKey);
	if (m_hasSceneHash && existingTex != 0 && sceneHash == m_lastSceneHash) {
		return existingTex;
	}

	m_meshCache.beginFrame();
	m_scenePass.maskSource = static_cast<int>(ecs::CompositeMaskSource::None);
	m_scenePass.dirty = true;

	auto drawScene = [&] {
		m_fill.begin(static_cast<float>(bakeW), static_cast<float>(bakeH));
		for (const auto& lp : prepared) {
			const entt::entity e = lp.entity;
			const auto& layer = ecs.getComponent<ecs::CPlotLayer>(e);
			const auto& bag = ecs.getComponent<ecs::CPaths>(e);
			const auto* pass = ecs.registry().try_get<ecs::CCompositePass>(e);

			// 1. Placed images under vector art.
			if (ecs.hasComponent<ecs::CImages>(e)) {
				const auto& images = ecs.getComponent<ecs::CImages>(e);
				for (size_t ii = 0; ii < images.items.size(); ++ii) {
					const auto& item = images.items[ii];
					if (item.size.x <= 0.f || item.size.y <= 0.f) {
						continue;
					}
					const glm::vec2 a = item.pos;
					const glm::vec2 b = item.pos + item.size;
					const unsigned int tex =
						ii < lp.imageTextures.size() ? lp.imageTextures[ii] : 0u;
					if (opts.outlineMode) {
						m_fill.strokeRect(a, b, hairlineMm, kOutlineCol);
						m_fill.strokeLine(a, b, hairlineMm, kOutlineCol);
						m_fill.strokeLine({a.x, b.y}, {b.x, a.y}, hairlineMm, kOutlineCol);
					} else if (tex) {
						m_fill.drawTexturedRect(tex, a, b, item.opacity, false);
					} else {
						m_fill.fillRect(a, b, kMissingFillCol);
						m_fill.strokeRect(a, b, hairlineMm, kMissingEdgeCol);
						m_fill.strokeLine(a, b, hairlineMm, kMissingEdgeCol);
						m_fill.strokeLine({a.x, b.y}, {b.x, a.y}, hairlineMm, kMissingEdgeCol);
					}
				}
			}

			// 2. Masked composited layer texture (if active).
			if (lp.composited && lp.maskTex) {
				m_fill.drawTexturedRect(lp.maskTex, {0.f, 0.f}, {w, h}, 1.f, true);
			}

			// 3. Vector paths (outline, fills, strokes).
			for (size_t pi = 0; pi < bag.paths.size(); ++pi) {
				if (bag.isTravel(pi)) {
					continue;
				}
				const bool isMask =
					pass &&
					pass->maskSource == static_cast<int>(ecs::CompositeMaskSource::PathIndex) &&
					static_cast<int>(pi) == pass->maskPathIndex;
				const uint64_t gk = lp.pathGeomKeys[pi];

				if (opts.outlineMode) {
					const auto& contours = m_meshCache.contours(bag.paths[pi], gk, tol);
					drawContoursRibbon(contours, hairlineMm, kOutlineCol);
					continue;
				}

				if (lp.composited) {
					continue;
				}

				glm::vec4 fillCol =
					layer.color.a > 0.f ? layer.color : glm::vec4{0.9f, 0.8f, 0.3f, 1.f};
				if (pi < bag.pathColors.size()) {
					fillCol = bag.pathColors[pi];
				}
				glm::vec4 strokeCol{0.f, 0.f, 0.f, 1.f};
				if (pi < bag.pathStrokeColors.size()) {
					strokeCol = bag.pathStrokeColors[pi];
				}

				if (bag.isFilled(pi) && !isMask) {
					const auto rule = bag.isEvenOdd(pi) ? pathEdit::PathFillRule::EvenOdd
														: pathEdit::PathFillRule::NonZero;
					const auto& mesh = m_meshCache.fillMesh(bag.paths[pi], gk, tol, rule);
					m_fill.fillTriangles(mesh.vertices, mesh.indices, presentFill(fillCol));
				}

				const bool wantStroke = bag.isStroked(pi) || isMask || !bag.isFilled(pi);
				if (wantStroke) {
					if (isMask) {
						const auto& contours = m_meshCache.contours(bag.paths[pi], gk, tol);
						drawContoursRibbon(contours, hairlineMm * 1.25f, kMaskOutlineCol);
					} else {
						const glm::vec4 col =
							bag.isStroked(pi)
								? (strokeCol.a > 1e-3f ? strokeCol : presentFill(fillCol))
								: presentFill(fillCol);
						const float widthMm = bag.strokeWidth(pi, 1.f);
						const float widthPx = widthMm * bakeScale;
						const bool dashed = bag.isDashed(pi);
						if (widthPx < 1.5f) {
							const auto& contours = m_meshCache.contours(bag.paths[pi], gk, tol);
							const float ribbonMm = std::max(hairlineMm, widthMm);
							if (dashed) {
								const uint64_t dk = pathEdit::VectorMeshCache::hashDash(
									gk, bag.pathDash[pi], bag.dashOffset(pi));
								const auto& dPolys = m_meshCache.dashContours(
									contours, dk, bag.pathDash[pi], bag.dashOffset(pi));
								drawContoursRibbon(dPolys, ribbonMm, col);
							} else {
								drawContoursRibbon(contours, ribbonMm, col);
							}
						} else {
							pathEdit::StrokeStyle st;
							st.widthMm = widthMm;
							st.cap = bag.strokeCap(pi);
							st.join = bag.strokeJoin(pi);
							st.miterLimit = bag.miterLimit(pi);
							if (dashed) {
								st.dash = bag.pathDash[pi];
								st.dashOffsetMm = bag.dashOffset(pi);
							}
							const uint64_t sk = pathEdit::VectorMeshCache::hashStrokeStyle(gk, st);
							const auto& smesh = m_meshCache.strokeMesh(bag.paths[pi], sk, st, tol);
							m_fill.fillTriangles(smesh.vertices, smesh.indices, col);
						}
					}
				}
			}

			// 4. Live text items (shaped outlines with compound counters).
			if (ecs.hasComponent<ecs::CTexts>(e)) {
				const auto& texts = ecs.getComponent<ecs::CTexts>(e);
				for (const auto& item : texts.items) {
					const std::string fontPath =
						opts.resolveFontPath ? opts.resolveFontPath(item) : item.fontPath;
					const uint64_t tk = hashTextItemKey(item, fontPath);
					const auto& shaped = cachedShapedText(item, fontPath, tk);
					for (size_t pi = 0; pi < shaped.paths.size(); ++pi) {
						const uint64_t gk =
							pathEdit::VectorMeshCache::hashPathGeometry(shaped.paths[pi], tol);
						if (opts.outlineMode) {
							const auto& tc = m_meshCache.contours(shaped.paths[pi], gk, tol);
							drawContoursRibbon(tc, hairlineMm, kOutlineCol);
						} else if (shaped.isFilled(pi)) {
							const auto& tmesh = m_meshCache.fillMesh(
								shaped.paths[pi], gk, tol, pathEdit::PathFillRule::NonZero);
							m_fill.fillTriangles(tmesh.vertices, tmesh.indices,
												 presentFill(item.rgba));
						}
					}
				}
			}
		}
		m_fill.end();
	};

	if (!m_sceneCompositor.bake(kSceneFboKey, m_scenePass, drawScene)) {
		return 0u;
	}
	m_lastSceneHash = sceneHash;
	m_hasSceneHash = true;
	m_meshCache.pruneUnused();
	pruneUnused();
	return m_sceneCompositor.presentTexture(kSceneFboKey);
}

void VectorSceneRenderer::drawToCurrentFramebuffer(MEcs& ecs,
												   const std::vector<entt::entity>& layers,
												   float paperW, float paperH, float viewW,
												   float viewH, const Options& opts) {
	if (viewW <= 0.f || viewH <= 0.f) {
		return;
	}
	const float w = paperW > 1.f ? paperW : 210.f;
	const float h = paperH > 1.f ? paperH : 297.f;
	const float scale = std::min(viewW / w, viewH / h);
	Options showOpts = opts;
	showOpts.pixelsPerMm = std::max(1.f, scale);
	const unsigned int tex = bakeTexture(ecs, layers, w, h, showOpts);
	if (!tex) {
		return;
	}
	const float drawW = w * scale;
	const float drawH = h * scale;
	const float x0 = (viewW - drawW) * 0.5f;
	const float y0 = (viewH - drawH) * 0.5f;
	m_fill.begin(viewW, viewH);
	m_fill.fillRect({x0, y0}, {x0 + drawW, y0 + drawH},
					{245.f / 255.f, 245.f / 255.f, 242.f / 255.f, 1.f});
	m_fill.drawTexturedRect(tex, {x0, y0}, {x0 + drawW, y0 + drawH}, 1.f, true);
	m_fill.end();
}

void VectorSceneRenderer::pruneUnused() {
	auto pruneMap = [gen = m_frameGen](auto& map) {
		for (auto it = map.begin(); it != map.end();) {
			if (it->second.lastGen != gen) {
				it = map.erase(it);
			} else {
				++it;
			}
		}
	};
	pruneMap(m_layerHashes);
	pruneMap(m_textCache);
}

} // namespace compositor
} // namespace rigkit
