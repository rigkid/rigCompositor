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

Same ordinals as `CRenderBlend` / `rig.render.blend` (`add`=6, `color-dodge`=12, `disabled`=18):

| Enum | String | Int |
|------|--------|-----|
| `Normal` | `normal` | 0 |
| `Multiply` | `multiply` | 1 |
| `Screen` | `screen` | 2 |
| `Overlay` | `overlay` | 3 |
| `Darken` | `darken` | 4 |
| `Lighten` | `lighten` | 5 |
| `Add` | `add` | 6 |
| `Subtract` | `subtract` | 7 |
| `Difference` | `difference` | 8 |
| `Exclusion` | `exclusion` | 9 |
| `HardLight` | `hard-light` | 10 |
| `SoftLight` | `soft-light` | 11 |
| `ColorDodge` | `color-dodge` | 12 |
| `ColorBurn` | `color-burn` | 13 |
| `Hue` | `hue` | 14 |
| `Saturation` | `saturation` | 15 |
| `Color` | `color` | 16 |
| `Luminosity` | `luminosity` | 17 |
| `Disabled` | `disabled` | 18 |

Helpers: `ecs::blendModeToString` / `ecs::blendModeFromString`

## Style

Format first-party `src/` and `examples/` with clang-format before commit (never `third_party/`).

```bash
./tools/format.sh
./tools/install-hooks.sh    # once per clone - pre-commit formats staged C/C++
```

Hooks only look for `clang-format` on PATH and warn, without formatting, when it is missing. Put it on PATH:

- **Windows:** install [LLVM](https://github.com/llvm/llvm-project/releases) (enable "Add LLVM to the system PATH"), or `winget install LLVM.LLVM`, then open a new shell. Confirm: `clang-format --version`.
- **macOS:** `brew install clang-format`
- **Linux:** `sudo apt install clang-format`

From a RigKit host checkout, `tools\install-hooks.bat` / `./tools/install-hooks.sh` wires every pack repo. Full policy: [RigKit packs Style](https://github.com/rigkid/RigKit/blob/main/packs/README.md#style).

[API/docs](https://rigkid.github.io/rigCompositor/)
