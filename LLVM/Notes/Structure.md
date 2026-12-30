# Structure of the assembly target

What has been decided about Quorum's LLVM target, where it connects to the
compiler, and what is still open. Read this before working on the target.
The rules for working on the compiler are in the quorum-compiler-targets
skill, not here.

**Keep it honest:** "Decided" means the user decided it. "Proposed" means
Claude suggested it and the user hasn't ruled on it. Line numbers are from
quorum-language at 3a193e635 (Quorum 14.52) and will drift, so search for the
names.

Last updated: 2026-12-30. Nothing has been written in quorum-language yet.

## Decided

| Decision | Detail |
|---|---|
| The target is called **assembly** | Constant `ASSEMBLY`. Not "LLVM" or "Native". LLVM's documentation calls its text format "LLVM assembly language", so the name says what the compiler writes |
| The first version does nothing | It can be chosen, and writes no output |
| Shared files | Whether the target may change files that all targets share is decided case by case. Show the exact code each time; one yes doesn't cover the next |
| quorum-llvm | A scratch repository, only on `main`, for experiments that can't break the standard library |
| LEGO Spike stays as it is | It keeps using Python and MicroPython. Machine code there isn't worth the work |
| No Intel Macs | Mac programs are for Arm only |
| One `.ll` for each platform | Pointer sizes and C's calling rules differ, so one file can't serve them all |
| Platform differences go in the runtime | The generated code calls something like "output this integer", and each platform supplies it |
| `.ll` files stay out of git | All of them, in every folder. `Main` needs `Programs/Main.ll`, and `BuildForEveryPlatform` needs `Programs/AddAndOutput.ll`, so a fresh clone has to write them again |
| Debug information, at some point | Debugging and profiling both need it. See `Debugging.md` and `Profiling.md` |
| Windows on Arm uses MinGW-w64 | Only Arm. Windows on Intel keeps Microsoft's files for now. Whether to switch completely is to be investigated |
| One LLVM writes all the machine code | Each platform's own tools only link. An old Android kit (LLVM 8) refused our `.ll`, but linked machine code from a newer LLVM |

## Names

| Where | Name | Status |
|---|---|---|
| Constant in `Compiler` and `CompilerRequest` | `ASSEMBLY = 4` | Name decided, value proposed |
| Command-line flag | `-assembly` | Proposed |
| Action on each opcode class | `WriteAssembly` | Proposed; sits beside `WriteJavaScript` and `WritePython` |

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
```

- The compiler is in `Library/Standard/Libraries/Language/Compile`. The
  opcode classes are in its `Translate` folder.
- `CompilerRequest`'s output type is the one that counts. `Compiler` has its
  own copy of the constants and of `SetOutputType`, but `Compile` never reads
  that copy.
- A type that matches no branch writes nothing.

## Integration points

### To make the target selectable (proposed, not written)

1. **`CompilerRequest.quorum`:** add the constant, and raise the limit in
   `SetOutputType` from `PYTHON` to `ASSEMBLY`. Above the limit, a type
   silently becomes Java bytecode. This step alone is enough to choose the
   target from code.
2. **`Compiler.quorum`:** the same two changes, plus:
   - the `WaitAnalysis` condition (about line 505), so that multitasking
     mistakes are reported as they are for the other targets;
   - a branch after `DOCUMENT` (about line 704).
3. **`SourceCode/Main.quorum`:** the flag, handled as `-python` is, and the
   help text. An unknown flag prints nothing today. "Build Successful" would
   be misleading while the target writes nothing.

Steps 1 and 2 change three existing lines in shared code: two limits and one
condition.

### Later

- **Opcode classes:** an action each. An expression has to give its parent
  the name of its result, as `%sum` in `%sum = add i32 1, 2`. That is closer
  to JavaScript and Python, which return text, than to bytecode's stack.
- **`Library.quorum`:** writes the library for JavaScript and Python, and
  will have to for this target.
- **quorum-test:** a way to run a script on this target, beside `Test`,
  `TestJavaScript` and `TestPython`.
- **Quorum Studio:** `BuildManager.quorum` maps project types to output types.

## Code generation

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

## Open questions

- Does the branch name `llvm` (lowercase) satisfy the rule that says `LLVM`?
- Garbage collection. It affects all the generated code, so it comes before
  objects.
- How `check` and `detect` work.
- How text is stored.
- Plugins: the library declares about 2,200 `system` actions in 207 files.
  Their desktop versions are Java, and the C code in quorum-natives is called
  through JNI.
- **To investigate: switching Windows completely to MinGW-w64,** Intel
  included, for both Quorum programs and `Windows.dll`. It would end the need
  for Microsoft's files and leave one way to build for Windows. First, the Arm
  version has to work on real Windows computers, with a screen reader and
  speech. Then compare the Intel version with today's.
- Which LLVM release to use (the scratch project uses Homebrew's 23), and
  whether Quorum ships LLVM's tools.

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

- Only the user may accept a license. Both settings are false by default.
- Alpine still updates its 3.20 packages, so the pinned ones can disappear.
  The download then fails, and the version and hashes need updating.

### Windows without Microsoft's files

**Decided: Windows on Arm links with MinGW-w64,** free Windows libraries that
may be shared. Intel keeps Microsoft's files for now. `PlatformDownloader` and
`PlatformBuilder` work this way. The notices that must go with each Arm
program are unpacked to `Downloads/mingw`, but nothing puts them beside the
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
- `Programs/Main.ll` does the same thing, written by hand. LLVM builds this
  one until the compiler can write it, so a change to `Program.quorum` has to be
  made here too.
- `LLVM/SourceCode/Main.quorum` compiles the program with Quorum, then builds
  `Main.ll` for the platforms in `ChoosePlatforms`, downloading what they
  need. For now that's only Mac. It writes to `LLVM/Run/Programs`, so that it
  never replaces its own running jar.
- `LLVM/SourceCode/BuildForEveryPlatform.quorum` builds
  `Programs/AddAndOutput.ll`, written by hand, for every platform.
- `Main.quorum` uses the compiler from the library it was built with, not the
  source in the checkout. A compiler change shows up only after the standard
  library is rebuilt and this project is built with it.
