# Text

How the assembly target will keep and handle `text`. See
[Structure.md](Structure.md) for the target as a whole, and for what "Decided"
and "Proposed" mean.

Last updated: 2026-12-30. Nothing here is written yet. Making text while a
program runs, such as `"a" + 5`, needs memory. It can start with the collector
that never frees. See [GarbageCollection.md](GarbageCollection.md). Text written
in the program needs no new memory, so it doesn't have to wait.

## Decided

- **Text is UTF-16 everywhere and never changes,** so that it matches Java.
  `GetSize` and `GetCharacter` count the same way as on Java.
- **Text comes later,** after arithmetic, variables and the other work that
  only needs integers, numbers and booleans.
- **All targets should agree.** They don't today. See below.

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
