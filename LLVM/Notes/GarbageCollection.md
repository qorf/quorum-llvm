# Garbage collection

Whether the assembly target should use an existing garbage collector or our
own. `Structure.md` explains "Decided" and "Proposed".

Last updated: 2026-12-30. Investigated only. Nothing here has been written,
and no collector is to be built yet.

## In short

- **The user strongly prefers writing our own,** because of specific goals.
  Those goals aren't written here yet, so nothing below assumes them.
- **The research supports that.** Good collectors exist under licenses we can
  use, but none is ready for all our platforms and also fits a program that
  draws frames.
- **Proposed: write our own, and learn from Whippet and Immix.** Hide the
  collector behind a small set of runtime functions, so that it can be replaced
  without changing the compiler.
- **One decision can't wait:** whether objects may move. It affects the
  generated code, the C code we call, and debugging.

## What Quorum needs

| Need | Why |
|---|---|
| All nine platforms | Mac, iPhone, simulator, Linux, Windows and Android, on Arm and Intel |
| Short pauses | At 60 frames a second, a frame has 16.7 ms for everything. At 120, it's 8.3 ms |
| Many threads | Tasks share one set of objects. See `Threads.md` |
| Circular references | An object made with a parent class holds its parent part, and that part points back (`hidden_`). On Java that's a circle in every such object |
| Memory from C | 65 places in quorum-natives use `GetPrimitiveArrayCritical`, which gives C an array's address |
| Outside resources | Images, sounds and graphics memory have to be freed at the right time. The library has 140 actions named `Dispose`, `Delete` or `Destroy`, though some delete other things, such as files |
| Fast start | A main reason for this target |
| Debugging | It has to work without optimization, and tools need to read the memory |

**Pauses on Java today,** from the plans repository:

| Program | Pause | Source |
|---|---|---|
| Studio starting up | Up to 35 ms, with 1.9 GB in use | `Plans/Studio/StartupTime.md` |
| Studio starting up, while recording allocations | Up to 49 ms | `Plans/Studio/TeamTabSpeed.md` |
| A physics scene, before it was improved | 5.2 ms on average, twice a second | `Plans/Physics/Done/BoxDestroyPerformance.md` |

A 35 ms pause misses two frames at 60 a second. After the physics scene was
changed to make far fewer objects, among other things, it was 3.2 ms, 0.74
times a second. Making fewer objects helps with any collector.

## Existing collectors

Licenses and platforms are from each project's own files, read on 2026-12-30.

| Collector | License | What it is | Problem for us |
|---|---|---|---|
| [Whippet](https://github.com/wingo/whippet) | MIT | A small C library, meant to be copied into a language. Several collectors behind one interface | Says it still needs Mac and Windows support, and testing on Arm |
| [MMTk](https://github.com/mmtk/mmtk-core) | MIT or Apache 2.0 | Research-quality collectors in Rust, including Immix and a concurrent one | Only Linux on Intel is guaranteed to work. Mac Arm is only guaranteed to build. Windows and iPhone aren't listed. Adds Rust to our build |
| [Memory Pool System](https://github.com/Ravenbrook/mps) | BSD 2-clause | Mature C library. Incremental, with generations | Lists Mac and Linux on Arm, but not Windows on Arm, iPhone or Android |
| [Boehm](https://github.com/bdwgc/bdwgc) | MIT-style | The classic for C. Guesses what is a pointer, so the compiler needs little | The widest support, including Windows on Arm in its settings. By default it stops the program for a whole collection |
| [Oilpan](https://github.com/v8/v8/tree/main/include/cppgc) | BSD-style | Chrome's C++ collector, partly concurrent | Each thread has its own objects, which doesn't suit tasks. Built for C++ classes |
| [.NET's](https://github.com/dotnet/runtime) | MIT | A full production collector | Expects .NET's object layout and runtime. Not investigated further |
| [Kotlin's](https://kotlinlang.org/docs/native-memory-manager.html) | Apache 2.0 | Mostly concurrent, for a language also compiled with LLVM | Part of Kotlin's runtime, not a library. The closest example to study |

The license isn't the obstacle for any of them. Each would need its copyright
notice shipped with Quorum programs. Not legal advice.

**If we had to use one:** Boehm would be quickest to get running, and Whippet
is the best design to build on. Boehm could be useful as a temporary collector,
or for comparing with ours.

## Why writing our own makes sense

- **The platforms.** We'd be doing the porting work for the best candidates
  anyway.
- **The compiler can tell the collector a lot.** It knows every class's fields,
  and that text never changes. A general library can't assume that.
- **The frame.** A game knows when it has time to spare. The collector could do
  a little work after each frame. General libraries mostly don't know.
- **The user's goals,** which a general library may not allow for.

What it costs:

- **Mistakes are hard to find.** An object freed too early shows up later,
  somewhere else, as a strange crash. The checks under "Testing" need to exist
  from the first version.
- **Concurrent collection is the hard part.** A simple collector is a modest
  project. One that works while the program runs is a much larger one.
- **We maintain it,** on every platform, for good.

## Decisions that affect the compiler

These have to be made before objects are generated, whoever writes the
collector.

### 1. May objects move?

| | Objects stay put | Objects may move |
|---|---|---|
| Making an object | Quick, if free space is kept in large runs | Quickest |
| Wasted gaps in memory | Can build up | Removed |
| C code holding an address | Safe while the object is in use | Has to ask for the object to be held still |
| Generated code | Simple | Every reference has to be found and updated |
| Debugging | An address keeps its meaning | It changes |

**Proposed: objects stay put, at first.** Immix, which Whippet's main collector
follows, shows a way to add moving later: it moves objects only when gaps build
up, and leaves alone any it isn't sure about. To keep that possible, C code
should always ask before keeping an address.

### 2. How does the collector find what an action is using?

| Way | How | For | Against |
|---|---|---|---|
| Guess from the stack | Anything that looks like an object's address counts | Generated code doesn't change. Works without optimization, and with C code | Sometimes keeps an object too long. Those objects can't move |
| Our own list | Each action records its references in a list for its thread | Exact and simple. Works everywhere | Slows every action. References can't stay in registers |
| LLVM's statepoints | LLVM writes tables that say where each reference is | Exact, and lets objects move | The most complicated. LLVM still calls it experimental, and says the code it makes is "somewhat poor" |

- LLVM's documentation says statepoints support only Arm and Intel 64-bit,
  which is all we use, apart from WebAssembly.
- WebAssembly can't look through its own stack either, so it needs our own
  list. See [WebAssembly.md](WebAssembly.md).
- **Tried:** one small action using statepoints built for Mac, iPhone, Android,
  Windows on Arm, and Intel Windows and Linux, with and without optimization.
  Each one contained the table. Nothing was run, and we'd still have to write
  the code that reads the tables and walks the stack on each system.
- LLVM's own ready-made list ("shadow stack") isn't safe with threads, so ours
  would need one list for each thread.

**Proposed: guess from the stack, but be exact inside objects,** where the
compiler knows every field. Whippet and Oilpan can both work this way. It
leaves statepoints open for later. Two warnings: registers have to be checked
too, and the optimizer may keep only an address in the middle of an object, so
the collector has to accept those.

### 3. Does storing a reference do extra work?

A collector that works alongside the program, or treats new objects
separately, has to know when references change. That takes a few instructions
at each store.

**Proposed: the compiler always calls a runtime function to store a reference
in an object.** At first it only stores, and LLVM can remove the call. Adding
the extra work later then won't change the compiler.

### 4. How do threads stop?

**Proposed:** generated code checks a flag at the start of actions and in
loops. `Threads.md` explains this, and why a waiting thread counts as stopped.
Interrupting threads from outside works differently on each system, and could
stop one half way through a change.

### 5. How is an object laid out?

- **On Java, one Quorum object is several.** Each parent class is a separate
  object, and so is a plugin's part. Putting them all in one piece of memory
  would mean fewer objects, and less for any collector to do. A reference to a
  parent part would then point into the middle of an object. This could help
  more than the choice of collector, but it hasn't been tested.
- **Hash codes.** By default, `GetHashCode` is Java's identity hash, and
  `Equals` compares those codes. It must not change during an object's life, so
  it can't be the address if objects ever move.

## What about counting references?

Each object counts what refers to it, and is freed when that reaches zero.
Pauses are short and memory is freed at once, but:

- Circles are never freed without a second collector to find them, and Quorum's
  parent parts make circles unless the layout changes.
- With several threads, each count has to be changed atomically, which is slow.
- Freeing one object can free thousands, which is a pause too.

It could still suit text, which never refers to anything else. Whether it suits
the rest depends on the user's goals.

## The runtime functions

**Proposed:** the compiler only knows about these, and never about the
collector behind them.

| Function | Purpose |
|---|---|
| Make an object, given its class | Memory comes back empty |
| Make an array, given its size | Large ones are kept separately |
| Store a reference | See decision 3 |
| Check whether to stop | See decision 4 |
| Thread starts, thread ends | See `Threads.md` |
| About to wait, done waiting | See `Threads.md` |
| Hold for C, release from C | Keeps an object alive and in place |
| Description of each class | Its size and where its references are, written by the compiler |

## A possible order

Each step works by itself, and later ones are optional.

1. **Never free anything.** Enough to get objects, text and errors working, and
   to run most small tests.
2. **Stop, mark, and free,** on one thread. Objects stay put.
3. **The same with several threads.**
4. **Free memory a little at a time,** as new objects are made, so that only
   the marking pauses the program.
5. **Mark while the program runs.** This is what makes pauses short with a
   large amount of memory. It uses the store function from decision 3.
6. **Treat new objects separately,** or move objects to close gaps, if
   measurements show a need.

Step 1 also gives the fastest possible start, and is a baseline to measure the
others against.

## Testing

- **Collect at every chance.** A setting that collects each time an object is
  made finds most mistakes quickly.
- **Fill freed memory with a known pattern,** so that using it fails at once.
- **Check everything after a collection:** each reference points at a real
  object.
- Run all of quorum-test this way, on Arm and Intel.
- Record every pause from the start, so that `Profiling.md` can use it. Measure
  the longest pause, not only the average.

## Open questions

- **What are the user's goals?** They could change most of the proposals here.
  The most useful to know:
  - the longest pause that's acceptable;
  - how much extra memory is acceptable;
  - whether programs should have any control, such as "collect now" or "not
    during this frame";
  - whether objects should be freed at a predictable time.
- Outside resources: a few plugins have clean-up code that Java runs when it
  frees them (some music and speech classes). Keep that idea, or require
  `Dispose`? `RequestGarbageCollection` also exists and needs a meaning.
- What it's written in. `Threads.md` proposes C for the runtime.
- On Android, Quorum's objects and Java's can refer to each other. Neither
  collector can see a circle that crosses between them.

## Not checked

- No collector was built or measured. The table comes from reading.
- Memory use and pauses on phones.
- Patents. Some collector techniques have been patented, so check before
  copying a recent design.
