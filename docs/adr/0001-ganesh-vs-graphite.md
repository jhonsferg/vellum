# ADR 0001: Skia GPU backend: Ganesh (Vulkan), not Graphite

**Status:** Accepted

## Context

Skia has two GPU backends: **Ganesh** (the mature one, with GL, Vulkan, Metal and D3D) and
**Graphite** (the new one, designed around Vulkan, Dawn and Metal, with better pipeline
precompilation and multithreaded recording). vellum needs the best GPU performance in a
standalone binary, outside Chromium and Android, where Graphite gets most of its attention.

## Decision

**Ganesh over Vulkan** is the only production backend, on Linux and on Windows. The GL backend
is not built, not even as a fallback.

## Consequences

- Ganesh is the proven backend for users of Skia outside Google's products, with a stable API.
- Adopting Graphite now would mean chasing a moving API without support for third parties.
- SkParagraph does not depend on the backend, so the decision does not tie down text layout.
- A single Vulkan backend keeps `render::GpuContext` simple and avoids a second D3D12 path.
- Migration path: `GpuContext` hides the context and swapchain behind its own interface.

## Review (December 2026): measured, Ganesh stays

### Graphite

Skia was built separately (chrome/m145) with `skia_enable_graphite = true` and the same scene
was drawn with both backends, without a window, at 1280×800 on an RX 9070 XT (RADV), for 600
frames. The scene had 80 paragraphs, rounded rectangles, curves and an image.

| Measure | Ganesh | Graphite |
|---|---|---|
| CPU per frame (median) | 0.31 ms | 0.18–0.21 ms |
| Frame finished on the GPU (median) | 0.43 ms | 0.28–0.32 ms |
| Start and first frame, with shader cache | 7–8 ms | 10–11 ms |
| Start and first frame, without it | 16–22 ms | 35–40 ms |
| Added memory | 6–15 MiB | 7–17 MiB |

It is viable: SkCanvas, SkParagraph, SkPicture, PDF and SVG do not change. The work is in
`GpuContext` (context, `Recorder`, submission and swapchain semaphores) and in a
`skgpu::graphite::ImageProvider`: **without it, raster images are not drawn and no error is
reported** (verified).

Not migrating now: it would save about 0.1 ms per frame on a 16 ms budget, for a somewhat
slower start. To be reopened if Skia announces the removal of Ganesh or if drawing starts to
weigh on frames.

### Impeller

`impeller.h` (Flutter's main branch) was reviewed. It has Vulkan and paragraphs, but lacks:

- the rectangles of a range of text (`getRectsForRange`), used by selection, search, cursor and
  spell checker;
- PDF, used to export and print;
- SVG, used for SVG images and badges.

Text would have to be rewritten and other libraries added for PDF and SVG. **Not viable** as a
replacement for Skia.
