# Debugging

How programs built by the assembly target could be debugged in Quorum Studio.
`Structure.md` explains "Decided" and "Proposed".

Last updated: 2026-12-30. Investigated only. Nothing here has been written.

## Decided

**The target will include debug information at some point.** Debugging and
profiling both depend on it, so it's a requirement, not an extra. Without it,
tools can't tell which line of Quorum a program is running.

## What it would take

It looks possible. LLVM carries debug information for any language, and writes
DWARF (Mac, Linux) or CodeView (Windows).

**Checked:** LLVM's `debugify` added test debug information to
`AddAndOutput.ll`, and LLDB matched a breakpoint to the right source line.
**Not checked:** stopping, stepping and reading variables, because the
sandbox blocked running the program under LLDB.

- **Compiler:** write line numbers and variables, as the opcode classes
  already do for Java bytecode (`VisitLineNumber`, `VisitLocalVariable`).
- **Quorum Studio:** its debugger uses Java's (JDI), behind an interface named
  `Debugger`. A second version could control `lldb-dap`, which comes with LLDB
  and gives editors breakpoints, stepping and variables.
- **The larger work** is showing text, arrays and objects clearly, and
  stopping on Quorum errors.
- Debug builds should be mostly unoptimized. Optimizing removes variables and
  merges lines.
