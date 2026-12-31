# Exceptions

What has to change once the assembly target has real errors (`check`,
`detect` and `alert`). See [Structure.md](Structure.md) for the target as a
whole. How errors will work hasn't been decided.

Last updated: 2026-12-30.

## Temporary code to replace

**The runtime prints some errors itself and ends the program.** It writes the
message by hand, such as this one in `Runtime.c`:

```c
StopWithError("Divide By Zero Error: An error occurred while attempting to divide by zero.", line);
```

That's only right while no program can catch an error. Once programs can, each
of these has to make a real Quorum error instead.

| Where | What it does now | What it should do |
|---|---|---|
| `Runtime.c`, `StopDividingByZero` | Prints the message and line, then calls `exit(0)` | Raise a `DivideByZeroError` |
| `Runtime.js`, `stopDividingByZero` | The same, by throwing `PROGRAM_STOPPED` | The same |
| `Runtime.c` and `Runtime.js`, `Quorum_Stop_For_Undefined` | Prints "The object being referenced is undefined." and the line, without Java's file, class and action | Raise the same error as Java |
| `Collector.c`, `StopWithoutMemory` | Prints "The program ran out of memory", then ends. Java's message hasn't been checked | Not decided. Making an error needs memory too |

Add a row here for every new error that the runtime prints itself.

When replacing them:

- **Take the message from the library,** not the runtime. It's already in
  `Libraries/Language/Errors/DivideByZeroError.quorum`, and a copy can drift.
- **Print the whole location.** Java also gives the file, class and action.
  We only print the line:

  ```
  Java:      file: Program.quorum,  class: Program,  action: Main,  line: 2
  Assembly:  line: 2
  ```

- **An error nobody catches** still has to print and end the program, as now.
  Java then ends with exit code 0, and so do we.
- **`AddIntegerDivision` in `AssemblyWriter`** passes the line number to the
  runtime. That may not be needed any more.
- **quorum-test's `MathEdges/Pass/IntegerDivideByZero`** checks this. It needs
  `check` and `detect`, so it can't run on this target yet.

## Recursion that never ends

Nothing checks for this yet, and it isn't decided what should happen. Tried
on a Mac on 2026-12-30, with an action that always calls itself:

| | What happens |
|---|---|
| Java | Prints a `StackOverflowError` and the list of calls |
| Assembly, not optimized | Crashes with no message |
| Assembly, optimized | Kept running until it was stopped after 10 seconds |

## See also

- [Threads.md](Threads.md), "Errors between threads": an error in a task has
  to reach whoever waits for it.
