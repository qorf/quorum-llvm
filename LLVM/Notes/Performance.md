# Speed

Why the assembly target may be worth building: how fast programs boot and run.
See also `Debugging.md` and `Profiling.md`.

Last updated: 2026-12-30. Investigated only. Nothing here has been written.

The main reason for the target is booting. The JVM starts by running code
slowly and compiles the busy parts as it goes, which causes trouble while
graphics and Vulkan start.

Measured on an Arm Mac, with Quorum 14.51 and its Java 21:

| Program | Time |
|---|---|
| `output 5` on the JVM | 47 ms, about 31 ms of it the JVM itself |
| `AddAndOutput.ll` built with LLVM, without Quorum's library | 3.5 ms |
| Quorum's compiler, compiling `output 5` | 0.40 s |
| The same, with the JIT turned off | 1.24 s |

In the compiler run, the JIT spent 0.55 s on 1,963 methods, mostly on other
processor cores.

These are guesses, not measurements. They leave out memory, which isn't
designed yet, and shaders:

| | Faster by |
|---|---|
| Boot: small programs | About 10 times |
| Boot: large programs without graphics | 3 to 8 times |
| Boot: graphical programs, Quorum's own code only | 2 to 5 times |
| After warming up: any program | About the same: 30% slower to 50% faster |

- A graphical program's whole boot gains less than its Quorum code does.
  Opening the window, starting Vulkan and loading files take about as long.
- Frames should be steadier. The JVM also compiles when a program first
  reaches new code, such as a new menu or scene.
- No graphical program has been measured. Do that before relying on these.
