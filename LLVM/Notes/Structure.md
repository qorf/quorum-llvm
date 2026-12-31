# Structure of the assembly target

What has been decided about Quorum's LLVM target, where it connects to the
compiler, and what is still open. Read this before working on the target.
The rules for working on the compiler are in the quorum-compiler-targets
skill, not here.

**Keep it honest:** "Decided" means the user decided it. "Proposed" means
Claude suggested it and the user hasn't ruled on it. Line numbers are from
quorum-language at 3a193e635 (Quorum 14.52) and will drift, so search for the
names.

Last updated: 2026-12-31. The compiler can write programs that only output
integers, numbers and booleans, keep them in variables and in a class's own
fields, do arithmetic (`+`, `-`, `*`, `/`, `mod` and minus signs), compare them, use
`and`, `or`, `not`, `if` and `repeat`, call actions in the same class, with
parameters and return values, use `me` and `on create`, cast between integers
and numbers, and call `GetMaximumValue`, `GetMinimumValue` and `IsInfinite` on
them. They can also output text, keep it in variables, fields, parameters and
return values, compare it, join it with other text, check if it's
`undefined`, and turn integers, numbers and booleans into text. They can make
objects of their own classes, with parents, fields and replaced actions. See
[Objects.md](Objects.md). Those classes can have system actions written in C. See
[Library.md](Library.md).

## Decided

| Decision | Detail |
|---|---|
| The target is called **assembly** | Constant `ASSEMBLY`. Not "LLVM" or "Native". LLVM's documentation calls its text format "LLVM assembly language", so the name says what the compiler writes |
| The first version is small | `output`, with integer, number and boolean constants and variables, arithmetic, comparisons, `and`, `or`, `not`, `if`, `repeat`, calling actions in the same class, fields and `on create` in a class without parents, and casts between integers and numbers. Anything else is a compile error with a line number, so a program is never built with parts missing |
| Assembly language is built in one buffer | `AssemblyWriter` holds one `TextBuilder`, and every opcode appends to it. Joining text would copy it again and again. Each action has a buffer of its own that is copied once, when the action ends, because only then is it known how much memory to reserve at its start |
| LLVM is pinned to 23.1.8 | From llvm-mingw 20261215, which also has MinGW-w64. LLVM's own site has no Mac version of 23.1.8 |
| Shared files | Whether the target may change files that all targets share is decided case by case. Show the exact code each time; one yes doesn't cover the next |
| quorum-llvm | A scratch repository, only on `main`, for experiments that can't break the standard library |
| LEGO Spike stays as it is | It keeps using Python and MicroPython. Machine code there isn't worth the work |
| No Intel Macs | Mac programs are for Arm only |
| One `.ll` for each platform | Pointer sizes and C's calling rules differ, so one file can't serve them all |
| Platform differences go in the runtime | The generated code calls something like "output this integer", and each platform supplies it |
| `.ll` files stay out of git | All of them, in every folder |
| Text is UTF-16, and comes later | To match Java. See [Strings.md](Strings.md) |
| The library is always compiled ahead | It ships already compiled, so no design may need it compiled together with a program. See [Objects.md](Objects.md) |
| The library ships as `.ll` files | One copy for every platform. See [Library.md](Library.md) |
| System actions are split | C source that ships with Quorum if they need no platform headers or outside library. The rest go in quorum-natives. See [Library.md](Library.md) |
| An object is one block of memory | Each class's part starts at the same place in every object of a program, and the program chooses the places. Written for a program's own classes. See [Objects.md](Objects.md) |
| WebAssembly is a platform | Built from the same `.ll`. See [WebAssembly.md](WebAssembly.md) |
| Multitasking behaves the same | `Libraries.Multitasking` means the same here as on the other targets. See `Threads.md` |
| Debug information, at some point | Debugging and profiling both need it. See `Debugging.md` and `Profiling.md` |
| Windows on Arm uses MinGW-w64 | Only Arm. Windows on Intel keeps Microsoft's files for now. Whether to switch completely is to be investigated |
| One LLVM writes all the machine code | Each platform's own tools only link. An old Android kit (LLVM 8) refused our `.ll`, but linked machine code from a newer LLVM |

## Names

| Where | Name | Status |
|---|---|---|
| Constant in `CompilerRequest` | `ASSEMBLY = 4` | Written |
| Command-line flag | `-assembly` | Proposed |
| Action on each opcode class | `WriteAssembly` | Written for class, action, block, output, integer, number, boolean and text constants, arithmetic, comparisons, `and`, `or`, `not`, `if`, `repeat`, `return`, `cast` between integers and numbers, making objects of the program's own classes, `me`, calling their actions, and assigning and reading variables and fields. The rest report an error |
| What the opcodes write to | `AssemblyWriter` | Written |
| What chooses the places in objects | `ObjectLayout` | Written |

Avoid `NATIVE`: in the parser it means the `system` keyword, and the
library's `Native` folder holds JNI files.

## How the compiler reaches a target

```
source -> parser -> symbol table, type checker -> opcode tree -> WaitAnalysis
    -> one branch per target, chosen by CompilerRequest:GetOutputType()
         JAVA_BYTECODE = 0   ClassOpcode:Write()            a jar
         JAVASCRIPT    = 1   ClassOpcode:WriteJavaScript()  one .js file
         DOCUMENT      = 2   DocumentationGenerator         web pages
         PYTHON        = 3   ClassOpcode:WritePython()      one .py file
         ASSEMBLY      = 4   ClassOpcode:WriteAssembly()    text for a .ll file
```

- The compiler is in `Library/Standard/Libraries/Language/Compile`. The
  opcode classes are in its `Translate` folder.
- `CompilerRequest`'s output type is the one that counts. `Compiler` has its
  own copy of the constants and of `SetOutputType`, but `Compile` never reads
  that copy.
- A type that matches no branch writes nothing.

## Integration points

### Written

- **`CompilerRequest.quorum`:** the constant, and the limit in
  `SetOutputType`. Above the limit, a type silently becomes Java bytecode.
- **`CompilerResult.quorum`:** `convertedAssembly` holds the finished text. The
  compiler doesn't write a file. Whoever asked for it does.
- **`Compiler.quorum`:** `WaitAnalysis` runs for every output type,
  documentation included, so a new target can't miss it. There is also a
  branch after `DOCUMENT`. Its own copy of the constants is unchanged, since nothing reads
  it.

The only existing shared code that changed is the limit and the
`WaitAnalysis` condition.

### Next

- **`SourceCode/Main.quorum`:** the `-assembly` flag, handled as `-python` is,
  and the help text. An unknown flag prints nothing today.

- **Joining text** inherits `WriteAssembly` from `BinaryOpcode`, which
  reports it as unsupported. Comparing text is reported by
  `ComparisonOpcode`.

### Later

- **Opcode classes:** the rest of them. `WriteAssembly` appends an opcode's
  instructions to the writer and returns the text for its value: `5` for a
  constant, or `%value1` after `%value1 = add i32 1, 2`. So an opcode asks for its
  values before it starts an instruction of its own.
- **`Library.quorum`:** writes the library for JavaScript and Python, and
  will have to for this target.
- **Quorum Studio:** `BuildManager.quorum` maps project types to output types.

## Code generation

- **`and` and `or` skip the right side** when the left side decides the
  answer, using jumps. LLVM's `phi` then picks the value by the label the
  program came from, so `AssemblyWriter` keeps track of the current label.
  Every action starts with the label `start` for this reason.
- **`if`, `repeat`, `and` and `or` share the same actions:** `CreateLabel`,
  `AddLabel`, `JumpTo` and `JumpToEither`. LLVM needs a jump just before
  every label.
- **An action's name has its class and parameter types in it,** such as
  `@"Program:Add:integer:integer"`, so actions with the same name but
  different parameters stay apart.
- **Parameters are copied into variables** at the start of the action, because
  an action can change them. The incoming values are named
  `%parameter.a`.
- **A jump can follow a return,** such as `ret i32 1` and then
  `br label %done1`. LLVM starts a new part for it and removes it.
- **An action that returns a value ends with `unreachable`.** That's only safe
  because the compiler already reports a missing return.
- **Calls go straight to the action, unless a child replaces it.** Then the call
  finds the object's own version in its class's table.
- **`me` is every action's first parameter,** written `ptr %me`.
- **A field is found with `getelementptr`,** at the place that `ObjectLayout`
  chose, in bytes from the start of the object, and then read or stored.
- **An undefined object is checked for** before a field or call, after the right
  side or the arguments are worked out, as on the bytecode target. `me` is never
  undefined, so it isn't checked.
- **Fields' starting values and `on create` are functions of their own,**
  `@"Main:starting values"` and `@"Main:on create"`. The spaces keep them from
  clashing with an action. They're separate because a parent's `on create`
  runs after the child's starting values.
- **The starting object is made like any other,** and its memory starts as zeros.
  The bytecode target also gives 0 for a field that is read before it has its value.
- **`WriteAssemblyAs` writes a value as the type that will hold it.** Use it
  wherever an integer may have to become a number.
- **Actions called on an integer or number,** such as `a:GetMaximumValue()`,
  are written by `WriteAssemblyOnValue`, by the action's name. The largest and
  smallest values are constants. `IsInfinite` removes the sign with LLVM's
  `llvm.fabs` and compares with infinity. In a chain, each call is made on the
  result of the one before.
- **Loops will need a regular check** once there are threads and garbage
  collection. See [Threads.md](Threads.md).
- **Comparing with a number that is NaN is false,** except `not=`. Java
  gives true for `<` and `<=` when one side is an integer, such as `1 < n`.
  That's a bug in the Java target, in `TypeChecker`, with its own task.
- **Casting a number to an integer** uses LLVM's `llvm.fptosi.sat`, which
  matches Java: it drops the fraction, stops at the largest or smallest
  integer, and gives 0 for NaN. Plain `fptosi` leaves those cases undefined.
- **An action's variables are reserved at its start** (`alloca`). Reserving
  one inside a loop uses more memory each time around, unless LLVM optimizes
  it away.
- **A variable's name has its type in it,** such as `%integer.a`. Two blocks
  can each have an `x` of a different type, and the period keeps names apart
  from our own `%value1`.
- **Blocks inside an action share its reserved variables.** Two blocks that
  each have an `integer x` use the same memory, so `ReserveVariable` reserves
  each type and name once.
- **`repeat times` works out its count once,** before the loop. The compiler
  makes two hidden variables for it, `0Loopy` and `0LoopyResult`. Assembly
  only uses the first, and the second is reserved but never used.
- **Integer `/` and `mod` call the runtime.** LLVM leaves dividing by zero,
  and the smallest integer divided by -1, undefined. A test printed 0 on Arm
  and crashed on Intel. Dividing by zero ends the program for now. See
  [Exceptions.md](Exceptions.md).
- **Number `mod` (`frem`) calls C's `fmod`.** Android needs `-lm` for it. On
  WebAssembly it comes from wasi-sdk's C library.
- **Text in quotes goes at the end of the `.ll` file,** as `@text1` and so on,
  because LLVM doesn't allow it inside an action. `AssemblyWriter:AddText` adds
  each different text once. See [Strings.md](Strings.md).
- **`undefined` is LLVM's `null`,** and a text in a variable is a `ptr`.
  `StoreVariable` marks every `ptr` it stores as `volatile`, for the collector.
- **Numbers print as they do on Java,** such as `5.0` and `1.0E-4`.
  `Runtime.c` and `Runtime.js` each do this, and matched Java on about 2
  million numbers. C's `printf` alone doesn't.
- **Booleans are passed as `i1 zeroext`,** because C expects the rest of the
  space to be zeros.

- **Proposed: write `.ll` text,** and let LLVM's tools do the rest. It can be
  read in review and needs no native binding. Bitcode (`.bc`) may suit a
  precompiled library later.
- **Pin the LLVM version.** LLVM's developer policy says the text format is
  not backwards compatible. Newer versions do read old bitcode, back to 3.0.
- **Integers are 32-bit and wrap.** Use plain `add`, `sub` and `mul`, never
  with `nsw` or `nuw`, which tell LLVM that overflow can't happen.
- **Work from Quorum types, not the stored Java opcodes.** `TypeChecker`
  stores Java instructions in the opcodes, including those for integer to
  number conversions.
- **Don't optimize in the compiler.** LLVM folds constants and more.
- **`output` needs a small runtime function.** C's `printf` can't print
  numbers exactly as Java does.
- **Leave room for debug information.** Each instruction will need its line
  in the Quorum source, so keep that at hand when writing the opcode actions.

## Testing with quorum-test

The runner window has an **Assembly (Mac only)** checkbox, off by default. For
a process without a window, use `-backends assembly`.

- **It needs a rebuilt library.** Run `RunLibrary`, then build QuorumTest, so
  that the runner has the current compiler. Run quorum-llvm's `Main` once
  too, since the runner uses its `Downloads/llvm`. The runtime comes from
  quorum-language.
- **Tests don't change for it.** `Test` and `TestFail` in `QuorumTest.quorum`
  also run each bytecode test on assembly, with the same expected lines.
- **`Fail.txt` marks two kinds of failure.** "Assembly, not supported yet"
  means the compiler said so. Plain "Assembly" is a wrong answer, a crash or
  a build that failed, so look at those first.
- **Tests that should fail to compile** pass only if the compiler finds the
  real mistake.
- **There's no time limit.** A program that never ends stops the whole run,
  on every target.

First run, on 2026-12-30, with every tester that runs scripts: 833 of 2,595
passed. Up to 645 of those are programs that should fail to compile. The other
1,762 tests are all "not supported yet", with no plain "Assembly" failures.
With fields, `me` and `on create`, the same day: 839 passed. With the largest
and smallest values and `IsInfinite`: 845. With fixed text: 887.
With text in variables and `undefined`: 910. With comparing text: 938.
With joining text: 956. With turning values into text: 976. With objects of a
program's own classes: 1,005.

**Expressions and type checks** (the Expressions, Type check and Type check
generated testers): 536 of 784 passed on 2026-12-31. The other 248, from
reading their source:

| What they need | Tests |
|---|---|
| Casting text to other types (7), and calling `GetCharacter`, `GetText` and `Compare` (3) | 10 |
| Library classes such as `Integer` and `Object`, `is`, or casts between classes, some with text too | 238 |

**Line numbers:** when an expression is split over several lines, an error gives
the line where the expression starts. Java gives a later one. Tried with dividing
by zero.

## Casts

`TypeChecker` decides which casts the language allows. What each needs:

| Cast | Status |
|---|---|
| Integer to number, number to integer | Written |
| A value to its own type, such as `cast(integer, 5)` | Works. The compiler drops the cast |
| Integer, number or boolean to text, and back | Needs text. Text to a value also needs errors, for text such as `"abc"` |
| Integer, number, boolean or text to `Object`, `Integer`, `Number`, `Boolean` or `Text`, and back | Needs objects. Text also needs text |
| One class to another, such as `cast(Dog, animal)` | Needs objects and inheritance, and an error if it isn't one |
| Boolean to integer or number, and back | Not allowed by the language. The classes for them exist, but nothing uses them |

## Open questions

- Does the branch name `llvm` (lowercase) satisfy the rule that says `LLVM`?
- Garbage collection: compiled programs use the collector. It doesn't handle
  threads yet. Escape analysis isn't built. See `GarbageCollection.md`.
- What the runtime is written in. C is proposed. See `Threads.md`, which covers
  how multitasking stays the same as on Java.
- How `check` and `detect` work.
- Plugins: where system actions go is decided. How quorum-natives is called
  without Java isn't. See
  [Library.md](Library.md).
- **To investigate: switching Windows completely to MinGW-w64,** Intel
  included, for both Quorum programs and `Windows.dll`. It would end the need
  for Microsoft's files and leave one way to build for Windows. First, the Arm
  version has to work on real Windows computers, with a screen reader and
  speech. Then compare the Intel version with today's.
- Whether Quorum ships LLVM's tools.

## Platforms

`Platforms` lists them, `PlatformDownloader` gets what each needs, and
`PlatformBuilder` builds. Only the platform passed in changes. The value is
separate from the compiler's output type: `ASSEMBLY` says what to write, and
the platform says what to write it for.

| Platform | Links with | Tested on 2026-12-30 |
|---|---|---|
| Mac (Arm) | Xcode | Built and run |
| iPhone, simulator | Xcode | Built. A bare program, not an app |
| Linux (Intel, Arm) | `ld.lld`, and musl from Alpine 3.20 | Built. Static, so it needs no libraries |
| Windows (Intel) | `lld-link`, and Microsoft's libraries through xwin | Built |
| Windows (Arm) | `ld.lld`, and MinGW-w64 (llvm-mingw 20261215) | Built |
| Android (Arm, Intel) | Google's NDK r30 | Built. A bare program, not an app |
| WebAssembly | `wasm-ld`, from wasi-sdk 35, which has its own LLVM | Built, and run in Node.js |

- Only the user may accept a license. Both settings are false by default.
- Alpine still updates its 3.20 packages, so the pinned ones can disappear.
  The download then fails, and the version and hashes need updating.

### Windows without Microsoft's files

**Decided: Windows on Arm links with MinGW-w64,** free Windows libraries that
may be shared. Intel keeps Microsoft's files for now. `PlatformDownloader` and
`PlatformBuilder` work this way. The notices that must go with each Arm
program are unpacked to `Downloads/llvm`, but nothing puts them beside the
program yet.

Why not Microsoft's files (from reading the 2019 and 2022 Build Tools
licenses; not legal advice):

- They can't be shared, so Quorum couldn't include them.
- They need a Visual Studio license, and are for programs made with Visual
  Studio. Each person building a Windows program would have to accept that.

What was tried on 2026-12-30, with llvm-mingw 20261215 (UCRT version). Nothing
was run on Windows:

| Tried | Result |
|---|---|
| A small program linked with MinGW-w64 | Links for Intel and Arm. Needs Windows 10 or later, and MinGW-w64's license notices must go with each program |
| The same, with no outside files | Links for Intel and Arm, using only a list of the functions it calls (`llvm-dlltool`). We would have to write the startup code |
| All of quorum-natives' `Windows.dll` | Builds for Intel and Arm, with the same 163 Java functions as today's. About 5 MB, up from 2.7 MB |

The `Windows.dll` changes are in `ARM/QuorumNatives.diff`, made against
quorum-natives on that date and not applied there. They add one header of
stand-ins and change a few lines in five files and `CMakeLists.txt`. They do
the same for Intel and Arm, though only Arm is to use them. Before using them:

- Review and test `RuntimeClass`, which every accessibility object is built
  on, with a screen reader on Windows. Test speech too.
- Check the 11 accessibility constants, which were filled in from memory.
- `DialogControl::IsModal` now calls Java with `CallBooleanMethod` instead of
  `CallObjectMethod`. `Resources.cpp` registers it as returning a boolean
  (`()Z`), so today's code uses the wrong call, whatever builds it.
- A Visual Studio build hasn't been tried with the changes.

To build it, set `MINGW` to the unpacked llvm-mingw folder. For Intel, use
`x86_64` and `AMD64` in place of `aarch64` and `ARM64`:

```
cmake -S . -B build/windows-arm -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=ARM64 \
  -DCMAKE_C_COMPILER=$MINGW/bin/aarch64-w64-mingw32-clang \
  -DCMAKE_CXX_COMPILER=$MINGW/bin/aarch64-w64-mingw32-clang++ \
  -DCMAKE_RC_COMPILER=$MINGW/bin/aarch64-w64-mingw32-windres \
  -DQUORUM_ATL_STANDIN=ON \
  "-DCMAKE_SHARED_LINKER_FLAGS=-static-libstdc++ -static-libgcc -Wl,-Bstatic -s" \
  "-DCMAKE_CXX_STANDARD_LIBRARIES=-Wl,-Bstatic -lc++ -lunwind"
cmake --build build/windows-arm
```

The last two settings put the C++ library inside `Windows.dll`. Without them
it needs `libc++.dll`, which people won't have.

### LEGO Spike: decided, change nothing

Quorum writes Python, Studio runs `mpy-cross`, and `program.mpy` is copied to
the hub. That stays. For the record, an `.mpy` file can hold machine code, but
it can only call a fixed list of MicroPython functions and has to match the
hub's MicroPython version, and it was never confirmed that LEGO's firmware
accepts it. LEGO stopped selling Spike directly in June 2026.

## The scratch project

- `LLVM/SourceCode/Program.quorum` is the program being compiled.
- `LLVM/SourceCode/Main.quorum` compiles it to `LLVM/Run/Programs/Program.ll`,
  then builds that for the platforms in `ChoosePlatforms`, downloading what
  they need. For now that's Mac and Windows on Intel.
- The runtime is in quorum-language, in
  `Library/Standard/Plugins/assembly/Runtime`. Its `Runtime.c` has the functions that
  compiled programs call. For now they output an integer, a number or a boolean, and divide integers.
  `Runtime.js` has the same for WebAssembly. The garbage collector is beside them.
- `LLVM/SourceCode/BuildForEveryPlatform.quorum` builds the `.ll` that `Main`
  wrote for every platform, so run `Main` first.
- `Programs/Main.ll` and `Programs/AddAndOutput.ll`, written by hand, are no
  longer used.
- `Main.quorum` uses the compiler from the library it was built with, not the
  source in the checkout. A compiler change shows up only after the standard
  library is rebuilt and this project is built with it.
