# Text

How the assembly target will keep and handle `text`. See
[Structure.md](Structure.md) for the target as a whole, and for what "Decided"
and "Proposed" mean.

Last updated: 2026-12-30. Text can be output, kept in variables, fields,
parameters and return values, compared, and joined with text, integers, numbers
and booleans, which can also be cast to text. Casting text to other types, and
actions such as `GetSize`, aren't written yet. New text comes from the garbage collector. See
[GarbageCollection.md](GarbageCollection.md).

## Decided

- **Text is UTF-16 everywhere and never changes,** so that it matches Java.
  `GetSize` and `GetCharacter` count the same way as on Java.
- **All targets should agree.** They don't today. See below.

## How it works now

A text is its size and then its UTF-16 pieces, in one block of memory. `"hi"` is:

```llvm
@text1 = private unnamed_addr constant { i32, [2 x i16] } { i32 2, [2 x i16] [i16 104, i16 105] }
```

- **A variable holds the text's address,** a `ptr`. Copying a text to another
  variable copies only the address, which is safe because text never changes.
- **`undefined` is an address of nothing,** `null` in LLVM. It's output as `null`,
  as on Java. `a = undefined` compares the address.
- **Comparing is `Quorum_Compare_Text`,** in `Text.c`. It gives less than 0, 0 or
  more than 0, which the program compares with 0. The first 16-bit pieces that
  differ decide, and if none do, the shorter text comes first. Java does the same.
  Comparing text with a text that's `undefined` outputs Java's error and ends the
  program.
- **Joining is `Quorum_Join_Text`,** also in `Text.c`. Each `+` makes a new text, as
  on Java. The program never works out how many bytes a text needs, because that
  is 64 bits on most platforms and 32 on WebAssembly, and one `.ll` file serves
  them all.
- **Integers and numbers become text** with `Quorum_Integer_To_Text` and
  `Quorum_Number_To_Text`. `Quorum_Write_Number` writes a number's characters, and
  outputting a number uses it too, so the two always agree.
- **A boolean picks one of two texts** written in the program, so it needs no new
  memory.
- **Rules for text go in `Text.c`,** which every platform shares. `Runtime.c` and
  `Runtime.js` only have what differs, such as output.
- **Output is UTF-8** from `Runtime.c`. `Runtime.js` reads the pieces directly.
- **Half of an emoji by itself** is output as `?`, as on Java.
- **Tried:** 15 lines with accents, an emoji, Hindi, tabs, empty text and a line
  break matched Java on a Mac and on WebAssembly in Node.js. So did 21 lines
  with variables, fields, parameters, return values and `undefined`, and 17
  pairs of texts with all six comparisons. Joining matched too, also with a
  collection each time a text was made.
- **Not checked:** the Windows console. It may show letters such as `é` wrongly,
  because it doesn't always expect UTF-8.

## Not chosen

| Option | Why not |
|---|---|
| One byte for each character when possible, otherwise UTF-16 | Behaves the same with less memory, and Java does this internally. Each operation has to handle both forms. Can be added later without programs noticing, if only the runtime knows how text is laid out |
| UTF-8 | `GetCharacter` gets slow, and sizes don't match Java without extra work |
| Each platform's own strings | Different rules on each platform |

## To do: make every target agree

The more consistent the language is everywhere, the better. This covers the
Java, JavaScript and Python targets too, and each change there needs its own
permission.

Tried on 2026-12-30:

| | Java | Python |
|---|---|---|
| `GetSize` of `"a😀é"` | 4 | 3 |
| `GetUnicodeInteger(1)` of the same text | 55357, half of the emoji | 128512 |
| `"😀" > "ﬀ"` | false | true |
| `GetHashCode` of `"a😀é"` | 57849829 | 4077322 |

- **Python** counts whole characters. Java counts UTF-16 units, and most emoji
  take two.
- **JavaScript** also uses UTF-16, so it should match Java here. Not tried.
- **Java's upper and lower case follow the computer's language.** `Text.java`
  calls `toUpperCase()` without naming a language, so `"i"` should come out
  differently on a Turkish computer. Found by reading, not tried. Decide on
  one rule for every target.
- Not compared yet: trimming, reading numbers from text, unusual capital
  letters, and comparing without case.
- quorum-test's text scripts have no emoji that we found. New ones would show
  these differences, and need permission first.

## Proposed

- **Our runtime has all the rules:** comparing, upper and lower case,
  trimming, hash codes, and reading numbers. It never asks the platform.
- **Convert only at the edges,** such as files, the screen and system calls.
  Mac, Linux and Android mostly want UTF-8 there. Windows and JavaScript want
  UTF-16.

## Garbage collection

- Text never refers to other objects, so the collector has nothing to follow
  inside it.
- Text never changes, so threads can share it without locks.
- Text written in the program, such as `"hi"`, is part of the program file.
  The collector ignores it, because it isn't in the collector's memory.
