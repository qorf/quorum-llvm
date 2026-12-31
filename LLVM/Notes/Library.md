# The library

How the assembly target ships the standard library, and where its system actions
are written. See [Objects.md](Objects.md) for how a compiled library works with
any program's classes.

Last updated: 2026-12-31. System actions work in a program's own classes. Nothing
from the library is compiled yet.

## Decided

- **The library ships as `.ll` files.** Quorum compiles the library ahead, as it
  always has. LLVM turns the `.ll` into machine code when a program is built. A
  user's computer never compiles the library's Quorum code.
- **System actions are split in two:**

| What it needs | Where it goes |
|---|---|
| No platform headers and no outside library, such as `Array`, `Text` and `Integer` | C source that ships with Quorum. The compiler builds it with LLVM |
| An operating system's headers or an outside library, such as graphics, sound and fonts | quorum-natives, built ahead for each platform |

- **Each system action is one C function,** and each object has a small space for
  the C code's data. See "How C system actions work".

## How C system actions work

Decided 2026-12-31. Written for a program's own classes. The library's will work the
same way, but its data places will be named, as in [Objects.md](Objects.md).

**Names.** The compiler's own name for the action, with each dot and colon turned
into an underscore. Parameter types are always in it, because 246 system actions
share a name with another in the same class. None of the 2,231 names clash. There
is one C file for each class, such as `Libraries/Containers/Array.c`.

| Quorum action | C function |
|---|---|
| `Integer:BitCount()` | `Libraries_Language_Types_Integer_BitCount` |
| `Array:GetNative(integer location)` | `Libraries_Containers_Array_GetNative_integer` |

**Data.** Every class with system actions has 8 bytes in its objects, which the C
code uses however it needs. They're placed like a field, and start as zero.
`Object` has none, or every object would be 8 bytes bigger.

| Class | What its 8 bytes hold |
|---|---|
| `Integer`, `Number`, `Boolean` | The value itself |
| `Text` | A reference to the text |
| `Array` | A reference to a block of items, with its size |
| Something in quorum-natives | Usually the address of the native object |

**Calls.** A system action is still an ordinary Quorum action. Its body finds the
data and calls C with the object, the data's address, and then the parameters. C
never needs to know an object's layout, and a child can replace a system action
like any other.

**The collector.** The 8 bytes are listed with the object's references. The
collector ignores values that aren't its own addresses. Each class's record counts
them apart from its references, because `CHECK_MEMORY` can't treat a plain value as a
broken reference. `Quorum_Make_Searched` makes memory that can hold references
anywhere, which `Array` will need.

**To write one in your own class:** put the class in `SourceCode/Program`, with a C
file beside it that includes `SystemActions.h`. `Main` builds every C file in that
folder. If a function is missing, linking fails and names it. There's no Quorum error
with a line number yet.

**Costs:**

- An `Integer` object takes 32 bytes of memory instead of 16, because its value is
  kept in its Quorum field and in the C data. Accepted for now. Changing it later
  wouldn't affect programs.
- Each call into C has an extra step. Optimizing everything together removed the
  Quorum half, but not the call into C. Apple's linker can't read our LLVM's files,
  so a Mac would need LLVM's own linker for this.

**Tested:** each kind of parameter and value, overloaded actions, `undefined`, two
parents that each keep data, replacing a system action from a child and the other way
around, and a growing list of 700 objects. These ran on a Mac, with and without
optimization, and on WebAssembly, and most also with `CHECK_MEMORY`. The answers were
worked out by hand, because a program's own system action needs a Java plugin on the
bytecode target.

## Where the C is

Everything is in `Library/Standard/Plugins/assembly` in quorum-language, beside
`javascript` and `python`:

| Folder | What it has |
|---|---|
| `Runtime` | What every program uses: output, text, the collector, `SystemActions.h` and the WebAssembly files |
| `Libraries` | One C file for each library class with system actions. Nothing is here yet |

quorum-llvm and quorum-test both use the runtime from there. quorum-test doesn't
build a class's own C file yet.

## Why `.ll` files

| | `.ll` files | Machine code |
|---|---|---|
| Copies | One for all 10 platforms | One for each platform |
| Building a program | Also turns the library classes it uses into machine code | Only links them |
| Speed of the program | LLVM can optimize the library and program together, if they're built that way | Reaching a field from library code keeps its extra read |
| LLVM version | Has to match the one that ships, since the text format can change | Matters much less |

Users need LLVM's tools either way, because their own program has to be built.

**Measured on a Mac, 2026-12-31,** with a stand-in made by copying a test program
until it had about 4,300 actions, a tenth of the library's 43,000. Real actions
are probably bigger, so expect more.

| | Result |
|---|---|
| Size as `.ll` | 2.4 MB |
| Size as machine code, for one platform | 0.8 MB |
| Time to optimize and build | 1.1 seconds |

## Why split the system actions

- **All in quorum-natives:** every small fix to `Array` would mean building every
  platform again, and LLVM can't normally optimize across the call.
- **All as C source:** graphics, sound and fonts need each platform's kits and
  libraries such as FreeType, which users don't have.

The runtime's C already works this way. It built for eight platforms with no
headers, in about 0.1 seconds each. WebAssembly's version is partly JavaScript,
and wasn't part of that test.

**How much there is:** the library declares 2,231 system actions in 207 classes.
For Quorum's bytecode target they are Java, in 554 files of about 94,000 lines.
quorum-natives has about 380 functions, written to be called from Java, so they
need another way in for this target.

## Proposed

- **One `.ll` file for each class.** The compiler builds a class the first time a
  program needs it, and keeps the result. From the source, `Array` reaches about
  15 classes, and `Game` about 1,750, so a first game build would be slower.
- **Library actions that can't be compiled yet are listed.** A program that could
  reach one gets a compile error, so no program is built with parts missing.

## What Array needs

1. Library classes, compiled ahead.
2. System actions. It has 16.
3. A block of references that the collector searches. Written, as
   `Quorum_Make_Searched`.
4. Errors. `Get`, `Set` and `Add` can `alert` an `InvalidLocationError`.
5. Generic classes, for `Array<Type>`.

**Proposed order:** library classes and system actions first, with `Object`,
`Boolean`, `Integer` and `Number`, which about 150 failing tests need. `Integer`,
`Number` and `Boolean` cast an `Object` to their own class, so casting between
classes comes before them. Then errors, generic classes and `Array`.

## Open questions

- How C code raises an error. This waits for errors in general.
- How native memory is freed when its object is, such as an image's.
- System actions in shared classes, such as `Math`, and calls on plain values, such
  as `5:BitCount()`.
- How quorum-natives' functions are called without Java.
- Whether WebAssembly pages can share one library file. See
  [WebAssembly.md](WebAssembly.md).
