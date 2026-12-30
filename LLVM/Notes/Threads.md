# Threads and multitasking

What the assembly target needs so that `Libraries.Multitasking` behaves
exactly as it does on Java. `Structure.md` explains "Decided" and "Proposed".

Last updated: 2026-12-30. Investigated only. Nothing here has been written.

## In short

- **Decided: it has to be semantically the same** as the library today.
- **LLVM doesn't provide threads.** It provides the pieces under them: atomic
  loads and stores, fences, and thread-local variables. Threads, locks and
  waiting come from each platform's system, through our runtime.
- **Proposed: copy the Java version's design.** Real threads that block when
  they wait. It's 967 lines of Java in five files. JavaScript's and Python's
  async approach isn't needed here. WebAssembly is the exception: see
  "WebAssembly pauses instead" below.
- **No new syntax and no library changes are needed.** `Task`, `Lines`, `Line`
  and `Key` reach the platform through `system` actions, and the `InSync`
  types are Quorum code built on `Key`.
- The hard parts are around the scheduler, not in it: the garbage collector,
  errors, and what happens when a program breaks the sharing rule.

## What has to stay the same

The rules are in the plans repository, `Plans/Tasks/Contract.md`. It calls
itself a working draft. The Java code is in
`Plugins/QuorumPlugins/src/main/java/plugins/quorum/Libraries/Multitasking`.

| Area | Rule |
|---|---|
| Lining up | `LineUp` never runs the task right away |
| Order | Each line starts its tasks in the order they lined up. Order between lines isn't promised |
| `Run` and `Then` | Back to back, on the same line. `Then` is skipped if `Run` fails |
| General line | Several tasks at once: processor cores minus one, at least one, unless `SetMaximumAtOnce` changes it. Idle threads stop after 30 seconds. `GetPlatformMaximumAtOnce` is 2147483647 |
| A line of your own | One task at a time. Its thread starts when a task arrives and ends when the line is empty |
| Main line | No thread of its own. Its tasks run only while the main program waits |
| Waiting helps | A waiting main program runs main-line tasks, and a waiting general-line thread runs general-line tasks. So tasks that wait on each other can't use up all the threads. Other threads just block |
| Timed waits | Never end early |
| Errors | The same error object reaches `Task:Wait`. `Lines:Wait` passes on the first one, once |
| `LineUpWhenDone` | If the earlier task fails, the next doesn't run, and counts as done with an error |
| `LineUpEvery` | One timer thread that only lines tasks up. A turn is skipped if the last one hasn't finished |
| `Key` | The same line may take it again. Only its holder may return it. `ReturnAndWait` gives back every hold and takes the same number again |
| Seeing results | After waiting for a task, everything it did is visible. The same goes for taking a key that another line returned |
| Identity | Each line has exactly one `Line` object, so `=` works |
| End of the program | When a desktop `Main` ends, tasks may be stopped part way |

One promise isn't built on any target: in a game, the main line should run
once per frame (`Plans/Tasks/MainLineDrain.md` has the design). This target
should match whatever Java does at the time.

## What LLVM gives us

### Sharing between threads

LLVM treats an ordinary load that races with another thread's store as
undefined, so the optimizer may assume it doesn't happen. Java never does
that: a race gives an old or a new value, never nonsense. Quorum tells
programs not to share changing objects between lines, but a program that
breaks the rule should misbehave as it does on Java, not corrupt memory.

**Proposed: every load and store of a field, array item or shared value is
`unordered`.** LLVM's documentation says this level exists to match Java's
memory model. Local variables stay ordinary.

It looks free. Compiled for Mac, Windows on Arm and Linux on Intel, an
`unordered` load gave the same instruction as an ordinary one:

```
load i32, ptr %p                              ldr w0, [x0]
load atomic i32, ptr %p unordered, align 4    ldr w0, [x0]
```

It can still stop some optimizations, such as turning a loop over an array
into vector instructions. That hasn't been measured, and matters for number
crunching.

| Needed for | Use |
|---|---|
| Ordinary fields and array items | `unordered` |
| A task's state, and other flags in the scheduler | `acquire` and `release`, or `seq_cst` to match Java's `volatile` exactly |
| Counters in the scheduler | `atomicrmw` and `cmpxchg` |
| A new object that another thread might see | A `release` fence after its memory is prepared, before it's stored anywhere |

The last row matters on Arm, where another thread could see the new object
before its contents. Without the fence it could follow a garbage pointer. The
fence is a real instruction on Arm (`dmb ish`) and nothing on Intel. Where it
goes decides the cost: one for each new object, or one for each store of a
reference.

### Thread-local variables

`thread_local` works in the `.ll`. The runtime needs it for the current line,
and later for each thread's memory. The cost differs: on a Mac each use calls
a function, while on Linux and Windows it's a few instructions. Generated code
that needs it often should fetch it once per action, or have it passed in.

### Coroutines: not needed

LLVM can split an action so that it pauses without blocking a thread. Java's
behavior doesn't need it: a waiting thread either blocks, or calls the next
task as an ordinary action, on its own stack.

## What our runtime has to supply

| Piece | Mac, iPhone, Linux, Android | Windows |
|---|---|---|
| Start a thread | `pthread_create` | `CreateThread` or `_beginthreadex` |
| Lock | `pthread_mutex_t` | `SRWLOCK` |
| Wait and wake | `pthread_cond_t` | `CONDITION_VARIABLE` |
| Clock that never goes backward | `clock_gettime(CLOCK_MONOTONIC)` | `QueryPerformanceCounter` |
| Number of processor cores | `sysconf` | `GetSystemInfo` |

These are standard calls, listed from general knowledge and not yet tried here.

- **Timed waits need care.** The ordinary pthreads one follows the wall clock,
  so changing the computer's time would change the wait. Linux and Android can
  switch it to the steady clock; Apple has its own version. Then check the
  time again before giving up, as Java does.
- **Set the stack size.** Java gives each thread 2 MB on this Mac. Systems
  have their own defaults for new threads, and some are much smaller (from
  memory, 512 KB on a Mac, and less with the musl library we use on Linux).
  Waiting threads
  run other tasks on their own stack, so they need room.
- **Running out of stack** is an error that a Java task can report. Here it
  would crash the program unless we check for it. The same goes for using an
  undefined object. Both belong with `check` and `detect`.

### Starting and stopping

- **The main thread.** `Main` runs on the program's first thread, so the
  runtime can record it before calling `Main`. That replaces
  `Lines.SetStartingThread` on desktop. It also means Mac windows work without
  Java's `-XstartOnFirstThread`.
- **On Android,** `Main` and the frames run on different threads, so Android's
  start-up code has to say which is the main one, as it does now.
- **When `Main` returns on desktop,** end the program without waiting for
  tasks. C's normal exit runs clean-up code while those threads still run,
  which can crash. Write out any waiting output, then end directly.
- **When `Main` returns on a phone,** the program carries on, and so must the
  lines.

### Threads that need the platform's permission

- **Android:** a thread has to attach to Java before it calls Java, and detach
  before it ends.
- **Apple:** a thread that calls Apple's libraries needs an autorelease pool,
  emptied for each task.
- **Windows:** a thread that uses COM (speech and accessibility) has to set it
  up first.

## WebAssembly pauses instead

**Decided: in a web browser, an action that waits pauses the program**, using
the browser's JavaScript Promise Integration (JSPI). A page's main thread
isn't allowed to block, so the Java design can't be used there. No code is
written yet. The reasons and the effect on graphics are in
[WebAssembly.md](WebAssembly.md).

- **No threads.** Tasks take turns, one at a time, as on the JavaScript
  target. The most at once is 1, which the library already promises for web
  browsers. The other rules above still apply.
- **The compiler's output stays the same.** Only the runtime differs, so the
  scheduler needs a second version for WebAssembly. The JavaScript target's
  scheduler (`Task.js`) already works in turns and is the one to follow.
- **Each paused task needs its own stack memory,** because LLVM keeps some
  variables in one area that every call shares. A frame that runs while a task
  is paused needs its own too.
- **Each paused task needs its own list of references** for the garbage
  collector, as each thread would elsewhere.
- **JavaScript has to start each task directly.** Pausing fails if there is
  JavaScript between the start of the task and the wait.
- **Frames never pause.** `WaitAnalysis` should already report an `Update`
  that waits. Worth a test.

## Errors between threads

A task's error is caught on one thread, kept in the task, and thrown on
another. That works if errors are ordinary objects.

- Catch every error where the task runs. One that escapes a thread ends the
  whole program.
- LLVM's divide is undefined when dividing by zero, so the generated code has
  to check and make a Quorum error. A task that divides by zero must fail like
  any other task.
- This depends on how `check` and `detect` are done, which is still open.

## Garbage collection

The two designs can't be separated. `GarbageCollection.md` covers the
collector. From the threads' side:

- **Every thread registers** when it starts and leaves when it ends, so that
  the collector can find what it's using.
- **Threads have to stop when asked.** Generated code checks a flag at the
  start of actions and in loops. A long loop without a check would hold up
  every other thread.
- **A waiting thread counts as stopped.** Before it blocks, on a key, a wait,
  a file or a graphics call, it says it isn't touching objects. It checks with
  the collector before it continues. Without this, one waiting task would
  freeze the program.
- **Never collect while holding one of the scheduler's locks,** or make a new
  object there, which could start a collection. Otherwise a stopped thread can
  hold the lock that the collector needs.
- **Tasks in line are in use.** So are kept errors, repeating tasks and `Line`
  objects, even when the program has no other reference to them.

## The compiler

- **`WaitAnalysis` already covers this target.** It now runs for every output
  type, so it reports the same mistakes as on the other targets.
  Nothing has to be written differently for an action that waits, as on Java.
- **`shared` classes need one safe creation.** See below.
- **Java plugins that make their own threads** need their own answer: process
  output, the file watcher, vibration, speech, and the compiler's jar writer.

### A possible bug in the Java target

Found by reading the code, not by making it happen. Nothing was changed.

A `shared` class is made the first time something uses it. The generated code
asks `SharedClass` for the object, and if there isn't one, makes it and stores
it. Nothing stops two tasks from doing that together, so each could make its
own, and one would be lost. The table is also a plain `HashMap`, which isn't
safe when several threads change it.

"The same as Java" shouldn't include this. **Proposed:** here, each shared
class is made exactly once, and a second thread waits for it. The wait has to
allow for a class that uses itself while it's being made. Whether to fix Java
is a separate decision.

## Which language to write it in

The scheduler needs atomics and locks, which Quorum doesn't offer, so it can't
be written only in Quorum without changing the language. **Proposed:** a small
runtime in C, with the platform differences in one file for each family of
systems. C needs no extra library on any platform. This is the user's choice,
and also decides what the garbage collector is written in.

## Testing

- `quorum-test/QuorumTest/Scripts/Wait` has the tests, such as `MainWaits`,
  `RunWaits`, `CheckAroundWait` and `ThenWaits`. They have to pass unchanged.
- LLVM's ThreadSanitizer finds races while a program runs. It would be good
  for the runtime. `unordered` hides races in Quorum programs from it.
- Thread mistakes depend on timing. Run tests many times, with one core and
  with many. Test on Arm, because Intel hides mistakes in memory order.

## Suggested order

1. A runtime that starts a thread, waits for it and ends, on every platform.
2. `Key`, then the `InSync` types.
3. A line of your own, then the main line.
4. The general line, with waiting threads that help.
5. Timers and `LineUpWhenDone`.

Objects, errors and the collector's design come first. The collector's rules
for threads have to be settled before step 1, even if the first collector is
simple.

## Not checked

- Nothing was run with threads. The LLVM results above come from reading the
  compiled instructions.
- The speed of `unordered` in loops.
- Thread-local variables on Android and iPhone.
