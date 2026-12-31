# Objects

How the assembly target stores objects, reaches their fields and calls their
actions.

Last updated: 2026-12-31. Objects of a program's own classes are written in the
compiler: see "What is written". Library classes aren't. The parts marked "tested
by hand" were run as hand-written LLVM assembly language, on a Mac and as
WebAssembly in Node.js.

"The bytecode target" means Quorum programs compiled to Java bytecode. That's
what the behavior here was checked against.

## What is written

A program's own classes, with any number of parents: making objects, fields
(`a`, `b:a`, `parent:A:a`, `b:parent:A:a`), calls to actions that a child
replaces, blueprints, `parent:A:Go()`, `me`, `=` and `not=` between objects, and
`undefined`. Using an undefined object ends the program with the error and line
number that the bytecode target gives.

**Still reported as unsupported:** library classes, `Object` included, and any
class with a library parent; `is`; casting between classes; and generic, shared
and error classes.

- **`ObjectLayout` chooses every place.** The compiler gives it all of the
  program's classes before it writes any of them. Parents are placed first, and a
  class goes after the furthest end of anything it shares an object with. That
  leaves about 11% of places empty across the library. Filling the first gap would
  leave about 7%, but takes more code.
- **The places are plain numbers in the code,** because only the program's own
  classes have them so far. The named places below come with library classes.
- **References and the link take 8 bytes everywhere,** though WebAssembly needs 4,
  so one `.ll` file still serves every platform.
- **Each class has a record,** such as `@"Dog:class"`: its table of actions, then
  the size and the places of its references, for the collector. An object links to
  the second part. The table is written backward, so place 1 is just before it.
- **`@"Dog:new object"` makes an object.** A class with blueprints has none.
- **An action uses the table only if a child in the program replaces it.** The rest
  are called directly.

## Decided

- **The library is always compiled before programs, and shipped that way.** This
  is a core part of distribution. No design may need the library and a program
  to be compiled together.
  It ships as `.ll` files. See [Library.md](Library.md).
- **An object is one block of memory.** It holds a link to its class, then a part
  for each parent, then its own part.
- **Each class's part starts at the same place in every object of a program.** The
  program chooses the places. The library uses them without knowing them.
- **Actions use the same idea.** Each class has one table, with a part for each
  parent.

## The layout

```
class Left                class Right               class Child is Left, Right
    integer a                 integer b                 integer c

place:      0       1        2      3
Left:    [ link |   a   ]
Right:   [ link | empty  |   b  ]
Child:   [ link |   a    |   b  |   c  ]
```

- **`Right`'s code is compiled once** and works on a `Right` and on a `Child`,
  because `b` is in the same place in both.
- **`me` is always the whole object.** Casting to a parent changes nothing, so
  `=` compares two addresses.
- **A parent that is reached twice has one part,** as on the bytecode target. If
  `Left` and `Right` both have the parent `Top`, a `Child` has one `Top` part.
- **The cost is some empty places.** Worked out for the whole library at once,
  about 7% of places are empty. The worst is `Drawable`, with 51 empty beside 84
  used. A program only needs places for the classes it uses.
- **The bytecode target makes one object for each parent,** about 2.4 for each
  Quorum object, averaged over the library's classes.

These counts come from a rough script that read the library's source.

### Fields with the same name

A parent and a child can each have a field called `bob`. Both are kept, each in
its own class's part. The compiler always knows which one is meant:

| Code | Which `bob` | Decided by |
|---|---|---|
| `bob` in one of `A`'s actions, even on a `B` | `A`'s | The class the code is in |
| `bob` or `me:bob` in one of `B`'s actions | `B`'s | The class the code is in |
| `parent:A:bob` in `B` | `A`'s | The parent it names |
| `b:bob`, where `b` is a `B` | `B`'s | The variable's type |
| `a:bob`, where `a` is an `A` holding a `B` | `A`'s | The variable's type |

A child can't use a parent's field by its plain name. It has to write
`parent:A:bob`. All of this was checked on the bytecode target, and the main
cases were tested by hand. About 400 library classes have a field name that also
appears in one of their parents.

## With a library compiled ahead

**The compiled library never changes.** It uses numbers that it doesn't define,
and each program defines them. The linker connects the two, just as it connects
a program to `Quorum_Output_Integer` in our runtime.

In the library:

```llvm
@"place of Button" = external constant i32
```

In each program, in bytes from the start of the object:

```llvm
@"place of Button" = constant i32 8
@"place of Stack"  = constant i32 12
```

When a program is built:

1. The compiler finds the fields and parents of every library class whose code
   the program will contain.
2. It chooses the places, and writes them into the program's file.
3. The linker copies the library code the program needs into the executable, and
   connects the names.

Nothing is worked out when the program starts. If a definition is missing, the
linker stops with an error, so a wrong place can't be used by accident.

**What the program's file has to define,** for its own classes and for every
library class it uses:

- where each class's part starts;
- how to reach each action that library code calls on an object;
- each class's record: its table of actions, its size and where its references
  are, for the collector. All of these depend on the places.

**Tested by hand:** one small library was compiled once, and two programs were
built with that same file. In the second, `class Mine is Button, Stack` combined
two library classes that the library never combines, and replaced an action that
library code calls. Both gave the right output, on the Mac with and without
optimization, and on WebAssembly. The files also compile for Linux, Android,
iPhone and Windows, but weren't run there.

**The cost** is one extra read to reach a field from library code. The extra work
in each build hasn't been measured with real library classes.

## Actions

**An action's code exists once in a program.** An object holds no actions, only
the link to its class. A class has one table, shared by all its objects. The
table holds addresses, not code.

| Code | What runs |
|---|---|
| `Name()` or `me:Name()`, even in a parent's action | The object's version, found through its class |
| `parent:Top:Name()` | Exactly `Top`'s version, called directly. Any action it calls still gets the child's version |
| `t:Name()`, where `t` is a `Top` holding a `Child` | `Child`'s version |

- **The table has a part for each parent,** in the same place in every class:

  ```
  Child's table: [ Top: Name → Child's | Left: Both → Child's | Right: Both → Child's ]
  ```

- **Two parents can have the same action.** Each keeps its own place, and the
  child's version goes in both. The compiler already reports an error if the
  child doesn't replace it.
- **Library code calls a short action that the program defines,** such as
  `"call Button:Name"`. It calls `Button`'s version directly if nothing in the
  program replaces it. Otherwise it uses the table.
- **An action that nothing replaces needs no place in a table.**
- **Private actions can be replaced too.** If `A` and `B` each have a private
  `Helper`, `A`'s own code calls `B`'s version on a `B`. The bytecode target does
  this, so we match it.

Calls through parents, `parent:`, and two parents with the same action were tested
by hand.

## Making an object

On the bytecode target, all starting values run first, parents before children.
Then each `on create` runs in the same order. An action called from a parent's
`on create` runs the child's version. We do the same.

## Proposed

- **Constants with a plain value aren't stored in objects.** About 40% of the
  library's fields are constants.
- **Hash codes come from the collector.** Objects don't move, so it can use the
  address. A collector that moves objects would need another way. `Integer`,
  `Number`, `Boolean` and `Text` work out theirs from their value, and should
  match the bytecode target.
- **An object is kept while one of its actions runs,** in case that action clears
  the last variable that holds it.
- **`is` and casting between classes** use a list of parents in the class's
  record. Not tested.

**Steps,** each shown before it's written:

1. Simple classes: making them, fields, calls, `=`, and the undefined error.
   Written.
2. Parents: replaced actions and `parent:` are written. `is` and casting between
   classes aren't.
3. Library classes, starting with `Object`.
4. `Integer`, `Number` and `Boolean`, with their casts.
5. `Text` objects and generic types.

## Not chosen

| Layout | Why not |
|---|---|
| Separate pieces, one for each parent, as on the bytecode target | More memory blocks to make and collect. Casting may switch pieces, so `=` and calls need a way back to the whole object |
| One block, with places looked up through the object's class | No empty places, but two or more extra reads for a field. Finding the entry in the class's record needs a fixed place or a search of its own |
| One block, with places fixed when the library is compiled | A program's class can combine two library parents whose parts overlap. In 20,000 random pairs of library classes with fields, 97% did |

## Open questions

- **What if a parent's starting value calls one of its own actions?** An example
  is `integer count = Start()` in `Dog`, when a program makes a `Puppy`. The
  bytecode target stops with an undefined error, though making a `Dog` works.
  Proposed: let it work here. The two targets would then differ. Not decided, but
  it's what the code does now, because stopping it would take extra code.
- **WebAssembly pages that share one library file.** The library would be loaded
  separately and not linked, so the places would have to reach it another way.
  See [WebAssembly.md](WebAssembly.md).
