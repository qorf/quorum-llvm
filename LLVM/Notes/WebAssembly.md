# WebAssembly

WebAssembly is a compact program format that web browsers can run. This is
what we know about building Quorum programs for it with LLVM. See
[Structure.md](Structure.md) for the assembly target as a whole.

**Keep it honest:** "Measured" and "tried" mean it was done. "Guess" means
nobody has checked.

Last updated: 2026-12-30.

## Decided

- WebAssembly is one of the platforms the assembly target can build for. It's
  a platform, like Mac or Windows, not a new output type in the compiler. The
  JavaScript target isn't affected.
- **When an action waits, the browser pauses the program** (JSPI). Tasks take
  turns, one at a time, as on the JavaScript target. No code is written yet.
  See Multitasking below.

## How it works now

To build it, add `chosen:Add(platforms:WEB_ASSEMBLY)` to `ChoosePlatforms` in
`Main.quorum`. It makes these in `Run/Programs/WebAssembly`:

| File | What it is |
|---|---|
| `Program.wasm` | The program |
| `Program.js` | Loads and runs it. A copy of the runtime's `Runtime.js` |
| `Program.html` | A page that shows the output |

- The compiler's `.ll` is used unchanged.
- The runtime is JavaScript, not `Runtime.c`. WebAssembly can call JavaScript
  directly, so it doesn't need Emscripten. Each new runtime function goes in
  `Runtime.c`, `Runtime.js` and `WebAssemblyFunctions.txt`.
- The garbage collector and the rules for text are the exceptions. They're the
  same C as elsewhere, linked with the small C library in wasi-sdk.
  `PlatformBuilder` compiles `Shared.c`, which includes both.
- The LLVM pinned for the other platforms can't write WebAssembly. This uses
  wasi-sdk 35 (LLVM 23.1.6): 178 MB to download, about 510 MB unpacked, and
  only downloaded when WebAssembly is chosen.
- Run it with `node Program.js`, or open the page from a web server. Browsers
  won't load it from a file that was double-clicked.

**Tested:** `output 5` and `output 2147483647` ran correctly in Node.js. The
page's JavaScript ran correctly against a small stand-in for a browser. It
hasn't been opened in a real browser.

## What gets harder later

- **Garbage collection.** It can use the same collector as the other platforms.
  WebAssembly keeps its variables where a program can't look, but LLVM also has a
  second stack in ordinary memory. Storing each reference with `store volatile`
  keeps it there, where the collector can find it. Three small tests in Node.js
  lost no objects this way, and all three did without it. See decision 2 in
  [GarbageCollection.md](GarbageCollection.md). Not looked into: browsers also
  have a garbage collector that WebAssembly can use, but its objects work
  differently from LLVM's ordinary memory.
- **Memory.** A program can't use more than 4 GB.
- **Threads and waiting.** See Multitasking below.
- **The web page.** WebAssembly can't change a page itself. Every change goes
  through JavaScript.
- **Plugins.** Each needs a WebAssembly or JavaScript version. Reusing the C++
  in quorum-natives would probably need Emscripten.

## Multitasking

**Tried:** LLVM compiled a small program that shares memory between threads.
Run in Node.js, one thread slept until another woke it, and saw its result.
Nothing was tried with `Libraries.Multitasking` or in a browser.

The problem is waiting, not running tasks. Quorum's `Wait` blocks on Java, but
a page's main thread isn't allowed to block. Three ways around it:

| Way | How | For | Against |
|---|---|---|---|
| Pause the program | The browser sets the program aside during a `Wait` and brings it back. Called JavaScript Promise Integration (JSPI) | Generated code doesn't change | One task at a time. Not in every browser yet |
| Write waiting actions differently | The compiler splits each action that can wait, as the JavaScript target does with `async` | Works in every browser | One task at a time. More compiler work, though `WaitAnalysis` already finds those actions, and LLVM's coroutines can split them |
| Real threads | The program runs in web workers that share memory, where blocking is allowed | Tasks really run at once | See below |

Real threads cost more than on a desktop:

- The server has to send two headers (`Cross-Origin-Opener-Policy` and
  `Cross-Origin-Embedder-Policy`). They can stop content from other sites,
  such as embedded videos, from loading unless that site allows it.
- Only the main thread can change the page, so every change has to be sent to
  it from the worker.
- The garbage collector has to stop every thread, and search each one's stack.

JSPI on 2026-12-30, from a web search: in Chrome and Edge since version 137.
Firefox planned it for 153. Safari isn't confirmed. Check again before
choosing.

**Decided: pause the program.** It matches what the library already promises
for web browsers, where the most tasks at once is 1. **Proposed for later:**
real threads as a choice, for heavy calculation, and splitting the actions if
a browser we need lacks JSPI.

### What pausing needs from us

- **A stack for each paused task.** The browser keeps each paused call's own
  variables, but LLVM also keeps some in ordinary memory, on one stack that
  every call shares. If one task pauses and another runs, they can overwrite
  each other there. Emscripten has had bug reports about this. Each task, and
  each frame that runs while one is paused, needs its own part of that memory,
  switched when a task pauses or continues.
- **The garbage collector has to search each paused task's stack,** the part in
  ordinary memory. A paused task's objects are still in use.
- **No JavaScript in the middle.** A pause fails if Quorum called JavaScript,
  which called Quorum, which then waits. JavaScript has to start each task
  directly, through an entry point that is allowed to pause.

### What it means for graphics

**Little changes, because frames don't pause.** This is from reading the
code. Nothing was run.

- Today the browser calls `ContinueGame` for each frame
  (`requestAnimationFrame` in `WebApplication.js`), and tasks run between
  frames. That stays the same: while a task or `Main` is paused, the browser
  is free, and frames keep coming.
- `WaitAnalysis` is meant to report an override that waits, if the library
  calls that action without waiting. That should include `Update`, so a frame
  would never pause halfway. It now runs for this target too. Worth a test.
- One task at a time also means a long calculation still freezes the page, as
  it does today. Pausing only helps when the program waits.
- **WebGL:** no effect. Its drawing calls finish without waiting.
- **WebGPU:** pausing helps. Finding the graphics card, setting it up and
  reading results back all make the program wait for the browser. With
  pausing, those can look like ordinary actions. Drawing itself doesn't wait.
- **Never pause while drawing a frame.** WebGPU's picture for a frame is only
  good until control returns to the browser, and WebGL may show or clear a
  half-drawn one. So reading back from the graphics card belongs in a task,
  not in `Update`.

## Graphics: WebGPU

- **Vulkan can't be used.** Browsers don't offer it to any page, WebAssembly
  included.
- **WebGPU is the closest thing.** It was designed around the same ideas as
  Vulkan, Metal and Direct3D 12.
- **WebAssembly would reach it through JavaScript,** the same way `output 5`
  works now. So the JavaScript target could use the same support, and it
  doesn't have to wait for WebAssembly.
- **The work:** a WebGPU version of the graphics code, and translating the
  Vulkan shaders to WebGPU's own language (WGSL).
- **Support, from a web search:** Chrome, Edge, Firefox and Safari all have
  it, but not on every system. Safari needs macOS or iOS 26. Firefox has it on
  Windows and newer Macs, and was still working on Linux and Android. Older
  browsers would need WebGL.

Nothing here was tried.

## Size

Measured, for today's standard library:

| | Size |
|---|---|
| JavaScript | 83 MB, or 7.9 MB with gzip |
| Java classes, unpacked | 65 MB |
| Java jar | 20 MB |
| Java's instructions alone, inside the classes | 7.6 MB |

**Guess for the whole library as WebAssembly:** about 20 MB (15 to 30), or 4
to 7 MB with gzip. This assumes two to three times the size of Java's
instructions, plus a few megabytes of tables and text.

- The library has about 418,000 compiled actions, and 95% are 30 bytes or
  less. Most are probably getters, setters and pass-along actions written for
  each parent class. Handling parents without those copies might bring the
  total down to 8 to 15 MB.
- The linker can leave out code that a program never uses. How well that works
  depends on inheritance: an action that might be called through a parent has
  to stay.

## Loading speed

Nothing here has been measured.

- The download would probably be about the same size as JavaScript's.
- Starting should be faster. Browsers can compile WebAssembly while it
  downloads, and don't have to read 83 MB of text. They already put off
  reading JavaScript that isn't used yet, so the gain may be smaller than the
  sizes suggest.
- Pages that mostly change the page may gain little. Games, charts and heavy
  calculation should gain more.
- **Several pages on one site:** browsers can keep the downloaded file, and
  often the compiled code, if every page uses the same file at the same
  address. That means one shared library file and a small file for each page.
  Memory isn't kept, so each page still starts the library again. JavaScript's
  library file can be cached in the same way.
- That works against sending each page only what it uses. A middle way is a
  small shared core, with large parts such as games loaded when needed.

**First step before relying on any of this:** measure how much of a real
Quorum page's load time goes to reading and compiling JavaScript.
