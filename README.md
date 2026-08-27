# rigCompositor


![preview](examples/compositor/img/preview.png)


FBO layer compositor: bake/blit with SVG/CSS blend modes and optional masks.

`Compositor` is the GLES present path. Callers supply draw callbacks for color
and mask - this pack does not walk a plot layer tree. POD is `CCompositePass`
on **rigPlotComponent**. Soft/CPU masks stay in **rigVectorEditor**.

## Usage

```cpp
#include "Compositor.h"
#include "SolidFillDrawer.h"

rigkit::compositor::Compositor compositor;
compositor.setCanvasSize(800, 800);
// compositor.setSamples(4); // optional; default -1 inherits window().samples

rigkit::ecs::CCompositePass pass;
pass.maskSource = static_cast<int>(rigkit::ecs::CompositeMaskSource::PathIndex);
pass.blendMode = static_cast<int>(rigkit::ecs::BlendMode::Normal);
pass.dirty = true;

compositor.composite(layer, pass,
	[&] { drawer.fillPolygon(stripes, color); },
	[&] { drawer.fillPolygon(maskCircle, white); });
```

Nested passes: call `composite()` from a parent `drawColor` callback. Each pass
owns its FBOs. `ecs::markCompositePassDirty` walks `CRelationship` parents.

Helpers in `LayerMaskOps.h`: `setPathLayerMask`, `clearLayerMask`,
`hasPathLayerMask`, `findLayerForMaskPath`, `markAllCompositePassesDirty`.

Destroy `Compositor` / `SolidFillDrawer` in `exit()` - their GL objects must
die before the window context.

## Mask sources

| `CompositeMaskSource` | Behaviour |
|-----------------------|-----------|
| `None` | Bake color; blit with `blendMode` only |
| `PathIndex` | Caller draws the path into the mask FBO (`drawMask`) |
| `PaintedFbo` / `SubtreeAlpha` | Reserved - still masked; caller supplies `drawMask` |

> Keep path mask entities un-parented so a layer walk never draws them as
content. Give path masks a fill - geometry alone draws nothing.

## Blend modes

Bake FBO MSAA: `CCompositePass::samples` (-1 inherits `Compositor::setSamples`, which
inherits `window().samples`). 0 is off. GLES without a multisample+resolve
extension falls back to 1.

`CCompositePass::blendMode` uses `ecs::BlendMode`. Blitting samples a backdrop
copy of the current framebuffer so non-separable modes (Overlay, Hue, ...) match
[Compositing and Blending Level 1](https://www.w3.org/TR/compositing-1/).

**SVG / CSS `mix-blend-mode` (16):**

| Enum | String |
|------|--------|
| `Normal` | `normal` |
| `Multiply` | `multiply` |
| `Screen` | `screen` |
| `Overlay` | `overlay` |
| `Darken` | `darken` |
| `Lighten` | `lighten` |
| `ColorDodge` | `color-dodge` |
| `ColorBurn` | `color-burn` |
| `HardLight` | `hard-light` |
| `SoftLight` | `soft-light` |
| `Difference` | `difference` |
| `Exclusion` | `exclusion` |
| `Hue` | `hue` |
| `Saturation` | `saturation` |
| `Color` | `color` |
| `Luminosity` | `luminosity` |

**Extras:**

| Enum | String |
|------|--------|
| `Add` | `add` |
| `Subtract` | `subtract` |
| `Disabled` | `disabled` |

Helpers: `ecs::blendModeToString` / `ecs::blendModeFromString`

## Example

[compositor](examples/compositor/) - checkerboard, striped layer masked by an
orbiting circle, nested Multiply bake. Press M to toggle the compositor.

```bash
cmake -S examples/compositor -B examples/compositor/build
cmake --build examples/compositor/build --target compositor
```

## Smoke

```bash
cmake --build examples/compositor/build --target compositor_smoke
./examples/compositor/build/bin/compositor_smoke
```

## Does not

- Walk plot layers (svgEditor / artboard wires that)
- Paint or edit masks (rigVectorEditor `SoftMaskOps`)
- Own a GL context - the app creates and destroys `Compositor`

[API/docs](https://rigkid.github.io/rigCompositor/)
