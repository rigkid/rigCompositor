# rigCompositor


![preview](examples/compositor/img/preview.png)


FBO layer masks and SVG/CSS blend modes.

| Piece | Role |
|-------|------|
| `CCompositePass` | POD on **rigPlotComponent** (mask source, blend mode, dirty) |
| `LayerMaskOps` | Set / clear / find path masks; syncs soft-mask fields on `CPlotLayer` |
| `Compositor` | GLES-friendly bake + blit (`sampler2D`, no `sampler2DRect`) |
| `SolidFillDrawer` | Minimal solid poly fill for bake callbacks |

CODE pack: GPU present. Soft/CPU masks stay in **rigVectorEditor** (`SoftMaskOps`).

**svgEditor:** Layers **Add Mask** writes `CCompositePass`; the artboard bakes masked layers and presents via `AddImage`.

## Hero

```bash
cmake -S packs/rigCompositor/examples/compositor -B packs/rigCompositor/examples/compositor/build
cmake --build packs/rigCompositor/examples/compositor/build
```

## Smoke

```bash
cmake -S examples/svgEditor -B examples/svgEditor/build
cmake --build examples/svgEditor/build --target compositor_smoke
```

## Later

- Dirty-only rebake (artboard rebakes composited layers each frame for now — Pi cost)
- PaintedFbo / SubtreeAlpha
- Non-Normal blend against paper backdrop in the ImGui artboard

[API/docs](https://rigkid.github.io/rigCompositor/)
