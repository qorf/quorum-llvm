# Profiling

How to see where programs built by the assembly target spend their time.
`Structure.md` explains "Decided" and "Proposed".

Last updated: 2026-12-30. Investigated only. Nothing here has been written.

## Decided

**The target will include debug information at some point.** Debugging and
profiling both depend on it, so it's a requirement, not an extra. Without it,
tools can't tell which line of Quorum a program is running.

## Choices

YourKit is for Java and .NET, so it won't work here. The choices:

- **Existing tools:** Instruments (Mac) and samply (Mac, Linux, Windows) show
  time by action, given debug information. Keep frame pointers, so that they
  can follow calls cheaply.
- **Our own:** the compiler adds optional timing to each action, for Studio to
  show. LLVM's own version of this, XRay, doesn't support Mac or Windows.
- **Tracy:** a free profiler with a C interface that already shows processor
  and Vulkan times together.

Memory profiling waits for the memory design.

## Processor and graphics times together

Possible, and half of it exists. `GraphicsTimer`
(`Libraries.Game.Graphics.Timing`) already measures the GPU's time for named
phases of each frame, such as "Shadows" and "G-buffer". `GraphicsTimingLog`
keeps, charts and writes them.

What's missing is a shared clock. The processor and the GPU each have their
own, and Vulkan's calibrated timestamps read both at the same moment, so that
one timeline can show an action beside the GPU work it caused. Quorum doesn't
turn that extension on yet. This doesn't depend on LLVM: it would work with
today's JVM programs too.

| | MoltenVK | KosmicKrisp |
|---|---|---|
| Timestamps | Yes | Yes, with a bug (below) |
| Calibrated timestamps | Listed | Listed |
| Runs on | Mac, iPhone | Mac only: Apple silicon and macOS 26 or later |

From each project's source on 2026-12-30. Neither was run.

- **KosmicKrisp's bug:** on an M4 Max, the fifth and later timestamps in a row,
  outside a render pass, read as 0 but are marked valid (Mesa issue 16668,
  open). A profiler has to reject zeros. Check whether `GraphicsTimer` is
  affected before using it with KosmicKrisp.
- **Apple's GPUs time render passes, not single draws,** whichever driver is
  used. A pass's time can be shown, but not each shader's when several share
  a pass.
- **Inside a shader,** use Xcode's GPU capture. KosmicKrisp can start one with
  `MESA_KK_GPU_CAPTURE`.
- `GraphicsTimer` doesn't support iOS or Android yet.
- Desktop programs reach Vulkan through LWJGL, a Java library. The assembly
  target can't use it, but quorum-natives already has C code for iOS and
  Android that calls Vulkan directly.
