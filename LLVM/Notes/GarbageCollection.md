# Garbage collection

The plan for the assembly target's garbage collector, and the reasons for it.
`Structure.md` explains "Decided" and "Proposed".

Last updated: 2026-12-31. The collector is written, for one thread, and passes
its own tests. Compiled programs use it for text and for objects of their own
classes. See "What is built".

## In short

- **Decided: we write our own.** Good collectors exist under licenses we can
  use, but none is ready for all our platforms and also fits a program that
  draws frames.
- **Decided: mark and sweep, objects stay put, equal-size slots.** Each block
  of memory holds slots of one size. See "The collector".
- **Decided: escape analysis as well,** so that fewer objects need the
  collector. See [EscapeAnalysis.md](EscapeAnalysis.md).
- **Decided: as far as is practical, the collector can be swapped later.** The
  compiler only knows a short list of runtime functions. See "Swapping the
  collector".
- **WebAssembly can use the same design,** if every reference is stored in a way
  that LLVM can't remove. See decision 2.
- The details below are proposals, and the sizes are starting points.

## What is built

In quorum-language's `Library/Standard/Plugins/assembly/Runtime`, apart from the tests,
which are in this repository's `LLVM/Tests`:

| File | What it has |
|---|---|
| `Collector.h` | The functions that the compiler and the rest of the runtime may use |
| `Shared.c` | Includes `Collector.c` and `Text.c`, which every platform shares |
| `Collector.c` | Chooses the collector. Also counts and reports memory |
| `Slots.c` | The collector described here |
| `NeverFree.c` | One that never frees, to compare with |
| `CollectorTest.c` | Tests both, without the Quorum compiler |

`Runtime.c` includes `Shared.c`. For WebAssembly, `PlatformBuilder` compiles
`Shared.c` by itself and links it with wasi-sdk's C library, for `calloc` and `free`. The
linker leaves out whatever a program doesn't use.

**Settings.** In `Main.quorum`, after `builder:SetDownloader(downloader)`:

```quorum
builder:AddCollectorSetting(builder:REPORT_MEMORY)
```

| Setting | What it does |
|---|---|
| `REPORT_MEMORY` | When the program ends, outputs the memory in use, the most in use, what came from the platform, the total made, the collections and the longest pause |
| `CHECK_MEMORY` | Collects each time something is made, and fills freed memory with a pattern. Very slow |
| `NEVER_FREE` | Uses `NeverFree.c` |

**What the compiler does now.** Joining text and making objects both ask the
collector for memory. Each class's record says how big its objects are and where
their references are.

- **`main` starts the collector,** then calls `Quorum_Run_Program`, which makes the
  starting object and runs it. The stack is only searched up to `main`, so that
  object can't be in `main`'s own memory.
- **References are stored with `store volatile`.** See decision 2. That covers
  variables, parameters, fields, and temporary values: what a call gives back, and
  what is read from a field, since a later call could change the field. C code in
  the runtime uses `KEEP_REFERENCE` for the same reason.
- **Each temporary value has its own place,** `%kept1` and so on, reserved at the
  start of the action. It stays until the action ends or the same line runs again,
  so some memory is freed later than it could be.
- **Tried:** the compiler's output for a small program, edited by hand to make each
  text while running and collect every time. It matched Java on a Mac and on
  WebAssembly. Without the `%kept` stores, WebAssembly output the wrong text.

**What it still has to do:**

- **Store references in objects through a runtime function,** if decision 3 goes
  that way. It stores them directly now.
- **Never pass a size that is as wide as an address:** `i64`, but `i32` on
  WebAssembly, and one `.ll` serves every platform. A class's record always uses
  `i32`. For text, `Text.c`
  works the size out, so the program never calls `Quorum_Make_Text`.

**Tried with real programs:** one that joined text 5,000 times in a loop made 75 MB
in total, and had at most 17 MB in use, with 4 collections of up to 0.2 ms on a
Mac. WebAssembly made the same amount with 4 collections.

**Not built:** threads, holding objects for C code, marking while the
program runs, and generations. Memory for blocks is reused, but never given back
to the platform.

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

These affect the generated code, whichever collector is behind it.

### 1. May objects move?

| | Objects stay put | Objects may move |
|---|---|---|
| Making an object | Quick, if free space is easy to find | Quickest |
| Wasted gaps in memory | Can build up | Removed |
| C code holding an address | Safe while the object is in use | Has to ask for the object to be held still |
| Generated code | Simple | Every reference has to be found and updated |
| Debugging | An address keeps its meaning | It changes |

**Decided: objects stay put.** Java and C# move them, and
Chrome moves some. Go, Safari and Kotlin (compiled without Java) don't. Immix, which Whippet's main collector
follows, shows a way to add moving later: it moves objects only when gaps build
up, and leaves alone any it isn't sure about. To keep that possible, C code
should always ask before keeping an address.

### 2. How does the collector find what an action is using?

| Way | How | For | Against |
|---|---|---|---|
| Guess from the stack | Anything that looks like an object's address counts | Generated code barely changes. Works without optimization, and with C code | Sometimes keeps an object too long. Those objects can't move |
| Our own list | Each action records its references in a list for its thread | Exact and simple. Works everywhere | Slows every action. References can't stay in registers |
| LLVM's statepoints | LLVM writes tables that say where each reference is | Exact, and lets objects move | The most complicated. LLVM still calls it experimental, and says the code it makes is "somewhat poor" |

- LLVM's documentation says statepoints support only Arm and Intel 64-bit,
  which is all we use, apart from WebAssembly.
- WebAssembly keeps its variables where a program can't look. The forced store
  below solves that.
- **Tried:** one small action using statepoints built for Mac, iPhone, Android,
  Windows on Arm, and Intel Windows and Linux, with and without optimization.
  Each one contained the table. Nothing was run, and we'd still have to write
  the code that reads the tables and walks the stack on each system.
- LLVM's own ready-made list ("shadow stack") isn't safe with threads, so ours
  would need one list for each thread.

**Proposed: guess from the stack, but be exact inside objects,** where the
compiler knows every field. Safari's collector guesses from the stack too. It
leaves statepoints open for later. The optimizer may keep only an address in the
middle of an object, so the collector has to accept those.

**Proposed: store every reference with `store volatile`, on every platform.**
LLVM may not remove such a store, so the reference is always on a stack in
ordinary memory, where the collector can find it. Registers don't have to be
searched:

```llvm
store volatile ptr %value1, ptr %a
```

- **Variables, parameters and temporary values** all need it. In
  `Combine(Tree(1), Tree(2))`, the first tree has to be kept while the second is
  made.
- **So do references inside an object on the stack.** LLVM can split such an
  object up.
- **Reading them stays ordinary,** so LLVM can still use its fast copy.

**Tried on 2026-12-30:** C programs that built trees, grew a list, and kept
references in an object on the stack. They collected each time an object was
made. WebAssembly ran in Node.js.

| Way | Objects lost on WebAssembly | WebAssembly time | Mac time |
|---|---|---|---|
| Nothing extra | Yes, in all three | 53 ms | 38 to 40 ms |
| **Forced store** | None | 59 ms | 40 to 41 ms |
| Our own list | None | 84 ms | 47 to 49 ms |
| Binaryen's `--spill-pointers` | None | 57 ms | Not needed |

- None of the ways lost objects on the Mac.
- The times are for a tiny action that calls itself, so they're close to a worst
  case. Our own list costs more because it does work each time an action starts
  and ends.
- Binaryen is one more tool to keep up to date. It also lost objects when its
  optimizer ran first with its default settings.
- **Not tried:** a real browser, threads, paused tasks, or code from the Quorum
  compiler. A small hand-written `.ll` file built for iPhone, Windows, Linux and
  Android.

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

- **Decided: an object and all its parents' parts are one block of memory.** See
  [Objects.md](Objects.md). On Quorum's bytecode target, each parent is a
  separate object, and so is a plugin's part. One block means fewer objects, and
  less for any collector to do. A reference is always to the start of the object,
  never to a parent's part.
- **Each program writes its classes' records,** which say how big an object is and
  where its references are, for library classes too. The library can't, because it
  is compiled before the places are chosen.
- **Hash codes.** By default, `GetHashCode` is Java's identity hash, and
  `Equals` compares those codes. It must not change during an object's life, so
  it can't be the address if objects ever move.

## The collector

**Decided: equal-size slots.** The other serious choice was open runs (Immix),
where objects of any size sit in order and new ones fill the gaps.

| | Equal-size slots | Open runs |
|---|---|---|
| Address in the middle of an object | Simple arithmetic finds the object | Needs a table of where objects start |
| Freeing one object early | Easy | Often gains nothing, because its line is still in use |
| Wasted space | Rounding up. A block with one survivor only takes that size | One small object holds a whole line |
| Objects made together | Apart, unless they're the same size | Side by side, which is faster to read |
| Memory for each thread | A block for each size it uses | One or two blocks |
| Moving objects later | Not a natural fit | Designed for it |

- **Why slots:** escape analysis needs to free single objects, and the stack can
  hold an address in the middle of an object, such as a field's. They're also easier to check and debug.
- **What we give up:** objects used together may not sit together.
- **It has been done.** [Safari's collector](https://webkit.org/blog/12967/understanding-gc-in-jsc-from-scratch/)
  uses 16 KB blocks of one size, doesn't move objects, guesses from the stack,
  treats new objects separately, and mostly marks while the program runs. Go
  also uses one size for each block, with 67 sizes.
- **Speed tests didn't decide this.** Results depend too much on the test.

**Proposed details:**

- **Blocks** are 16 KB and start at a multiple of 16 KB. Rounding an address
  down finds its block, and a division finds its slot. Check first that the
  address is in our memory at all.
- **About 24 slot sizes:** every 16 bytes up to 128, then four for each doubling
  up to 2 KB. Above 128 bytes, rounding wastes less than 20%.
- **Larger objects** get their own memory from the platform.
- **Two small tables at the front of each block,** "in use" and "marked", with
  one bit for each slot. Sweeping copies the second over the first, and never
  touches the objects.
- **Sweep a block only when its space is needed.** Then only marking pauses the
  program. All sweeping has to finish before the next marking.
- **Marking keeps its own list of work,** so a long chain of objects can't
  overflow the stack.
- **Text has its own blocks,** which are never searched. Text written in the
  program is outside our memory, so it's ignored.
- **Collect when memory in use has doubled,** but not before about 16 MB. Small
  programs would never collect, which protects start-up time.
- **No memory left:** collect, then print an error and end the program.

**The cost:** marking and the longest pause grow with the memory in use.
Collecting when memory doubles spreads that out, so it adds a roughly constant
amount to each byte made. Only marking while the program runs shortens the
longest pause.

## Generations, later

"Generational" means that most collections look only at new objects, because
most objects are used briefly. Here, an object that survives would keep its mark,
which means "old". The next small collection would look only at objects without
one ("sticky mark bits"). It needs the store function from decision 3.

| Source | Result |
|---|---|
| [Shahriyar and others, 2014](https://doi.org/10.1145/2660193.2660198), Java | This kind of collector, in open runs and guessing from the stack, was 4% slower than a mature one that moves new objects. Knowing the stack exactly, 2% |
| The same paper | Collectors that keep free space in lists were clearly slower. Boehm's was 12% slower. The authors blame objects being scattered in memory. We'd use a table and fill slots in order, which avoids part of that |
| [Go's team, 2018](https://go.dev/blog/ismmkeynote) | Built one with sticky marks, and dropped it |
| [Whippet's author, 2025](https://wingolog.org/archives/2025/02/09/baffled-by-generational-garbage-collection) | In two small benchmarks, generational took longer at every memory size. The author didn't know why, and doubted the tests |
| [Free-Me, 2006](https://doi.org/10.1145/1133981.1134024), Java | Freeing from the compiler saved 22% of the time with plain mark and sweep, and nothing with a generational collector that moves new objects |

- **Generations compete with escape analysis.** Both are for short-lived
  objects. Go's team said that young objects "live and die young on the stack",
  and each store cost about 4 to 5% of the program's time.
- **They don't shorten the longest pause.** A full collection still looks at
  everything in use.
- **Proposed:** mark while the program runs first. Add generations only if real
  Quorum programs show a need, with escape analysis on. Counting how long
  objects last would settle it, and Java's recording tools can do that today.

## Freeing some objects without the collector

**Decided:** use the collector in general, but end an object's life with its
action when the compiler can prove nothing else has it.
[EscapeAnalysis.md](EscapeAnalysis.md) has the plan, the papers, and
an estimate: about 18 to 29% of the places in the library that make an object,
if the compiler knows classes.

Whenever the compiler can't tell, the answer has to be "might leave". An object
might leave if an action:

- stores it in a field, or in another variable that lives longer;
- returns it, or uses it as an error;
- passes it to an action that lets it leave;
- passes it to a built-in (`system`) action that isn't known to be safe;
- calls an action that a child class might override with one that lets it leave.

What this means for the collector:

- **`on create` can give `me` away.** The same rules find that. `Object a`
  names the exact class, so no override can be missed in its own actions.
- **Best use: keep such an object on the stack,** so there is nothing to tell
  the collector. An error then ends it correctly too. Telling the collector
  suits objects too large for the stack.
- **An object's own objects are separate.** If `a` holds an `Array`, the array
  still needs the collector, unless it is proved never to leave `a`. The
  collector also has to look for references inside objects on the stack.
- **A mistake is serious:** the program would use memory that something else
  has. Test with ended objects filled with a known pattern.

| In a C test, 40-byte objects | Time for each |
|---|---|
| On the stack | 1.0 ns |
| Freed at the end, and reused from our own list | 1.5 ns |
| New memory each time, never freed | 3.1 ns |
| `calloc` and `free` | 23 ns |

LLVM works out the same thing for simple calls (`captures(none)`), but only
when optimizing, and not through actions that can be overridden.

## What about counting references?

Each object counts what refers to it, and is freed when that reaches zero.
Pauses are short and memory is freed at once, but:

- Circles are never freed without a second collector to find them, and Quorum's
  parent parts make circles unless the layout changes.
- With several threads, each count has to be changed atomically, which is slow.
- Freeing one object can free thousands, which is a pause too.

It could still suit text, which never refers to anything else. Whether it suits
the rest depends on the user's goals.

## Swapping the collector

**Swap it when a program is built, not while it runs.** Objects that already
exist would be laid out the old way. Each collector is its own C file with the
same functions, and `PlatformBuilder` chooses one.

The compiler only knows about these, and never about the collector behind them:

| Function | Purpose |
|---|---|
| Make an object, given its class | Memory comes back as zeros |
| Make a text or an array, given its size | The same |
| Store a reference, given the object, the field and the new value | See decision 3 |
| End an object early | From escape analysis. Only a hint, so a collector may ignore it |
| Hold for C, release from C | Keeps an object alive and in place |
| Get an object's identity number | For `GetHashCode`, so that it never depends on addresses |
| Check whether to stop | See decision 4 |
| Thread starts, thread ends | See `Threads.md` |
| About to wait, done waiting | See `Threads.md` |

The compiler also writes a description of each class: its size, and where its
references are.

**Rules that keep swapping possible:**

- Any address inside an object counts, not only its start.
- Compiled code never reads the collector's own data. An object starts with only
  a link to its class.
- `AssemblyWriter` has one place that loads references and one that stores them.
- C code never assumes that an address stays good, unless it holds the object.

| Later swap | Does the compiler change? |
|---|---|
| Never free, equal-size slots, or open runs | No |
| Marking while the program runs, or generations | No, once the store function and the stop checks are in use |
| Moving some objects to close gaps | Probably not, if anything seen on the stack stays put |
| Moving everything, as Java does | Yes. It needs exact tables of references |

## The order

**Proposed.** Each step works by itself.

1. **The functions, with a collector that never frees.** Text can use it. A loop
   that grows a text one character at a time uses about 100 MB by 10,000
   characters and 10 GB by 100,000, so it isn't for releasing.
2. **Class descriptions, and making objects.**
3. **Equal-size slots, on one thread,** with the checks under "Testing".
4. **Escape analysis.**
5. **Several threads.**
6. **Mark while the program runs.** This is what makes pauses short with a
   large amount of memory.
7. **Generations,** if measurements show a need.

**Keep the collector that never frees, and run quorum-test on both.** That
proves swapping works, and gives a baseline.

## Testing

**`CollectorTest.c`** outputs a line for each test. From the `LLVM` folder:

```bash
R=../../quorum-language/Quorum/Library/Standard/Plugins/assembly/Runtime; xcrun clang -O2 -I$R Tests/CollectorTest.c $R/Collector.c -o Build/CollectorTest && Build/CollectorTest
```

Add `-DCHECK_MEMORY` or `-DNEVER_FREE` to test those. On 2026-12-30 every test
passed on a Mac, as an Intel Mac program, and on WebAssembly in Node.js, with and
without optimization. With searched memory and system actions' data added, they
passed again on 2026-12-31, on a Mac and WebAssembly. It caught all 13 mistakes that were put in copies of
`Slots.c` on purpose. A small hand-written `.ll` program that uses the collector
ran on a Mac and WebAssembly, and built for Windows, Android and iPhone. For
Linux, the runtime was only compiled.

For compiled programs, later:

- **Turn escape analysis off** with a setting, to tell which part a mistake is in.
- **Collect at every chance.** A setting that collects each time an object is
  made finds most mistakes quickly.
- **Fill freed memory with a known pattern,** so that using it fails at once.
- **Check everything after a collection:** each reference points at a real
  object.
- Run all of quorum-test this way, on Arm and Intel.
- Record every pause from the start, so that `Profiling.md` can use it. Measure
  the longest pause, not only the average.

## Open questions

- **What are the user's goals?** They could change the details here. The most
  useful to know:
  - the longest pause that's acceptable;
  - how much extra memory is acceptable;
  - whether programs should have any control, such as "collect now" or "not
    during this frame";
  - whether objects should be freed at a predictable time.
- Outside resources: a few plugins have clean-up code that Java runs when it
  frees them (some music and speech classes). Keep that idea, or require
  `Dispose`? `RequestGarbageCollection` also exists and needs a meaning.
- On Android, Quorum's objects and Java's can refer to each other. Neither
  collector can see a circle that crosses between them.

## Not checked

- The collector on Windows, Linux or a phone, or in a real browser.
- Apart from decision 2, the comparisons with other designs come from reading.
- How several parents are laid out in one object.
- How long objects last in real Quorum programs. It decides whether generations
  are worth it.
- Memory use and pauses on phones.
- Patents. Some collector techniques have been patented, so check before
  copying a recent design.
