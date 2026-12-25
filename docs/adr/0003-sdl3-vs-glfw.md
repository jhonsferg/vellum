# ADR 0003: Window and input: SDL3, not GLFW

**Status:** Accepted

## Context

Skia does not create windows or handle input. vellum needs a portable library for that, with
first-class Vulkan surfaces. The candidates were **GLFW** and **SDL3**.

## Decision

**SDL3**, wrapped in `src/platform/` (`Window`, `InputEvent`, `Clipboard`) so that the rest of
the application does not call it directly.

## Consequences

- vellum is an editor: SDL3 has much better text and IME events, which GLFW handles poorly.
- Clipboard and drag and drop of files are built in.
- Vulkan support is as good as GLFW's.
- The unused subsystems of SDL3 are no real cost.
- Replacing the window library would only touch `src/platform/`.
