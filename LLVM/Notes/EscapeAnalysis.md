# Escape analysis

Escape analysis works out whether an object can still be used after the action
that made it ends. If it can't, the object "stays", and doesn't need the
garbage collector. This file lists the research and what it means for Quorum.
[GarbageCollection.md](GarbageCollection.md) covers the collector.

Last updated: 2026-12-30. **Decided:** the assembly target will have it.
Nothing here has been built.

## In short

- **It can be done safely, for some objects.** When the compiler can't tell,
  it has to assume that the object leaves.
- **Knowing which action a call really runs matters most.** In a rough estimate
  on Quorum's library, objects proved to stay went from 6% to 29% once the
  script knew each object's class.
- **The gain depends on the collector.** The better a collector handles
  short-lived objects, the less there is to win. Ours is plain mark and sweep,
  which is where it helps the most.

## The plan

**Proposed.** It's a step in the compiler, after type checking. Each place that
makes an object gets one of these answers:

| Answer | What happens |
|---|---|
| Stays, with a small fixed size | Goes on the stack |
| Stays, but is large, or is in an action that calls itself | Made normally, then ended early |
| Might leave, or can't tell | Left to the collector |

- **Ending early is only a hint.** If an error skips it, the collector frees the
  object later.
- **References inside an object on the stack** need the forced store. See
  decision 2 in [GarbageCollection.md](GarbageCollection.md).
- **It can be turned off** with a setting, to find mistakes.

Build it in stages, from "Ways to prove more":

1. Know the exact class, and summarize what each action does with `me` and each
   parameter. By the estimate below, about 18% of the places stay.
2. Describe the built-in actions. About 29%.
3. Returned objects, containers, and the rest.

**The library is always compiled ahead of time.** Each action's summary has to be
saved with it, or its calls count as "might leave".

## The papers

The starting point is Blanchet's 1998 paper. A search of two paper indexes
found 98 papers that cite it. These are the ones that looked relevant, from
their titles, plus some related ones. Most were not read, so each says how much
was.

### Read, in full or in part

1. Blanchet, B. (1998). Escape analysis. *POPL '98*, 25–37.
   <https://doi.org/10.1145/268946.268949>. **Read in full.**
2. Whaley, J., & Rinard, M. (1999). Compositional pointer and escape analysis
   for Java programs. *OOPSLA '99*, 187–206.
   <https://doi.org/10.1145/320384.320400>. Cites 1. Key parts read.
3. Stilkerich, I., Lang, C., Erhardt, C., Bay, C., & Stilkerich, M. (2017). The
   perfect getaway: Using escape analysis in embedded real-time systems. *ACM
   Transactions on Embedded Computing Systems, 16*(4), Article 99.
   <https://doi.org/10.1145/3035542>. Cites 1. Key parts read.
4. Mokhefi, F., Ducasse, S., Tesone, P., & Fabresse, L. (2025). Static escape
   analysis in Pharo: Towards minimizing object allocations. *IWST 2025*,
   Gdansk, Poland. Cites 1. Key parts read.
5. Guyer, S. Z., McKinley, K. S., & Frampton, D. (2006). Free-Me: A static
   analysis for automatic individual object reclamation. *PLDI 2006*, 364–375.
   <https://doi.org/10.1145/1133981.1134024>. Key parts read.
6. Peng, H., Zhang, Y., Ernst, M. D., Chen, J., & Ding, B. (2025). GoFree:
   Reducing garbage collection via compiler-inserted freeing. *CGO 2025*,
   675–688. <https://doi.org/10.1145/3696443.3708925>. Key parts read.
7. Anand, A., Adithya, S., Rustagi, S., Seth, P., Sundaresan, V., Maier, D.,
   Nandivada, V. K., & Thakur, M. (2024). Optimistic stack allocation and
   dynamic heapification for managed runtimes. *Proceedings of the ACM on
   Programming Languages, 8*(PLDI), 296–319. <https://doi.org/10.1145/3656389>.
   Key parts read.
8. Stadler, L., Würthinger, T., & Mössenböck, H. (2014). Partial escape analysis
   and scalar replacement for Java. *CGO 2014*, 165–174.
   <https://doi.org/10.1145/2581122.2544157>. Key parts read.
9. Malloy, P. J. (2025). Directly freeing user memory to reduce GC work. Design
   proposal for Go. <https://go.dev/issue/74299>. Key parts read.

Papers 5 to 9 were not in the list of papers that cite Blanchet's.

### Summary only

10. Ding, B., Li, Q., Zhang, Y., Tang, F., & Chen, J. (2024). MEA2: A
    lightweight field-sensitive escape analysis with points-to calculation for
    Golang. *Proceedings of the ACM on Programming Languages, 8*(OOPSLA2),
    1362–1389. <https://doi.org/10.1145/3689759>
11. Choi, J.-D., Gupta, M., Serrano, M., Sreedhar, V. C., & Midkiff, S. (1999).
    Escape analysis for Java. *OOPSLA '99*, 1–19.
    <https://doi.org/10.1145/320384.320386>
12. Lang, C., & Stilkerich, I. (2020). Design and implementation of an escape
    analysis in the context of safety-critical embedded systems. *ACM
    Transactions on Embedded Computing Systems, 19*(1), Article 6.
    <https://doi.org/10.1145/3372133>
13. Hallenberg, N., Elsman, M., & Tofte, M. (2002). Combining region inference
    and garbage collection. *PLDI 2002*, 141–152.
    <https://doi.org/10.1145/512529.512547>
14. Wang, C., Zhang, M., Jiang, Y., Zhang, H., Xing, Z., & Gu, M. (2020). Escape
    from escape analysis of Golang. *ICSE-SEIP 2020*, 142–151.
    <https://doi.org/10.1145/3377813.3381368>
15. Gay, D., & Steensgaard, B. (2000). Fast escape analysis and stack allocation
    for object-based programs. *Compiler Construction 2000*, 82–93.
    <https://doi.org/10.1007/3-540-46423-9_6>

### Not read, chosen by title

**Escape analysis for objects**

16. Blanchet, B. (1999). Escape analysis for object-oriented languages:
    Application to Java. *OOPSLA '99*, 20–34.
    <https://doi.org/10.1145/320384.320387>
17. Blanchet, B. (2003). Escape analysis for Java: Theory and practice. *ACM
    Transactions on Programming Languages and Systems, 25*(6), 713–775.
    <https://doi.org/10.1145/945885.945886>. **The best one to read next.**
18. Choi, J.-D., Gupta, M., Serrano, M. J., Sreedhar, V. C., & Midkiff, S. P.
    (2003). Stack allocation and synchronization optimizations for Java using
    escape analysis. *ACM Transactions on Programming Languages and Systems,
    25*(6), 876–910. <https://doi.org/10.1145/945885.945892>
19. Stilkerich, I., Lang, C., Erhardt, C., & Stilkerich, M. (2015). A practical
    getaway: Applications of escape analysis in embedded real-time systems.
    *LCTES 2015*. <https://doi.org/10.1145/2670529.2754961>. The shorter,
    earlier version of 3.
20. Weingarten, M. E., Theodoridis, T., & Prokopec, A. (2022).
    Inlining-benefit prediction with interprocedural partial escape analysis.
    *VMIL 2022*, 13–24. <https://doi.org/10.1145/3563838.3567677>

**Objects inside, or owned by, other objects**

21. Dolby, J., & Chien, A. (2000). An automatic object inlining optimization and
    its evaluation. *PLDI 2000*, 345–357.
    <https://doi.org/10.1145/349299.349344>
22. Clarke, D., Östlund, J., Sergey, I., & Wrigstad, T. (2013). Ownership types:
    A survey. In *Aliasing in Object-Oriented Programming*, 15–58.
    <https://doi.org/10.1007/978-3-642-36946-9_3>
23. Sergey, I., & Clarke, D. (2012). Gradual ownership types. *ESOP 2012*,
    579–599. <https://doi.org/10.1007/978-3-642-28869-2_29>

**When the compiler can't see the whole program**

24. Xue, J., & Nguyen, P. H. (2005). Completeness analysis for incomplete
    object-oriented programs. *Compiler Construction 2005*, 271–286.
    <https://doi.org/10.1007/978-3-540-31985-6_21>
25. Xue, J., Nguyen, P. H., & Potter, J. (2007). Interprocedural side-effect
    analysis for incomplete object-oriented software modules. *Journal of
    Systems and Software, 80*(1), 92–105.
    <https://doi.org/10.1016/j.jss.2006.06.015>
26. Smaragdakis, Y., & Kastrinis, G. (2018). Defensive points-to analysis:
    Effective soundness via laziness. *ECOOP 2018*, 23:1–23:28.
    <https://doi.org/10.4230/LIPIcs.ECOOP.2018.23>

**Freeing or reusing memory from the compiler**

27. Elsman, M., & Hallenberg, N. (2020). On the effects of integrating
    region-based memory management and generational garbage collection in ML.
    *PADL 2020*, 95–112. <https://doi.org/10.1007/978-3-030-39197-3_7>
28. Elsman, M. (2023). Garbage-collection safety for region-based
    type-polymorphic programs. *Proceedings of the ACM on Programming Languages,
    7*(PLDI), 221–243. <https://doi.org/10.1145/3591229>
29. Lee, O., & Yi, K. (2004). Experiments on the effectiveness of an automatic
    insertion of memory reuses into ML-like programs. *ISMM 2004*, 97–107.
    <https://doi.org/10.1145/1029873.1029885>
30. Lee, O., Yang, H., & Yi, K. (2005). Static insertion of safe and effective
    memory reuse commands into ML-like programs. *Science of Computer
    Programming, 58*(1–2), 141–178. <https://doi.org/10.1016/j.scico.2005.02.007>
31. Mazur, N. (2004). *Compile-time garbage collection for the declarative
    language Mercury* (Doctoral thesis, Katholieke Universiteit Leuven).

**Threads**

32. Carlsson, R., Sagonas, K., & Wilhelmsson, J. (2006). Message analysis for
    concurrent programs using message passing. *ACM Transactions on Programming
    Languages and Systems, 28*(4), 715–746.
    <https://doi.org/10.1145/1146809.1146813>
33. Steensgaard, B. (2000). Thread-specific heaps for multi-threaded programs.
    *ISMM 2000*, 18–24. <https://doi.org/10.1145/362422.362432>

## What the papers measured

The percentages count different things in different languages, so they can't be
ranked against each other.

| Paper | Result |
|---|---|
| Blanchet 1998 | Inlining small functions raised the share on the stack from 11% to 17–25%, in one large program |
| Whaley and Rinard 1999 | 22 to 95% of objects on the stack |
| Free-Me 2006 | Freed 32% of objects on average. Limited to what a stack could do, 21% |
| Partial escape analysis 2014 | Up to 58.5% less memory made |
| KESO 2017 | 30% of the places that make objects could use the stack. 44% once callers could own returned objects, but memory use barely changed (50.7% to 50.4% of the original) |
| MEA2 2024 | 7.9% fewer places that make collected objects than Go, on average |
| Guess, then move, 2024 | 43% of objects on the stack, on average |
| GoFree 2025 | Freed 14% of memory. 2% less time |
| Pharo 2025 | 280 candidates in 24,000 methods. Its calls have many possible targets |

## An estimate for Quorum

A rough script read the standard library's source, and followed the 11,660
places where an action makes an object.

| What the compiler knows | Proved to stay |
|---|---|
| Only the names of actions being called | 5% |
| Also, that built-in actions keep things only in their own object | 6% |
| Classes, but nothing about built-in actions | 18% |
| **Classes, and what built-in actions keep** | **29%** |

In the last case, these leave in only one way:

| How it leaves | Places |
|---|---|
| Kept by another object made along the way | 14% |
| Returned to the caller | 12% |
| Kept by the object whose action made it | 10% |

- These are the most that more work could recover. The next owner would also
  have to stay.
- **It can be wrong in both directions.** It reads source as text. Of nine
  "stays" answers checked by eye, one looked doubtful.
- It counts places in the source, not objects made while running.
- An earlier script, with different rules, gave 13% and 22%. These replace it.

## Ways to prove more

In the order that looks best. None changes the language.

1. **Know the exact class.** `Object a` names it, so a call on `a` has one
   target. For any other variable, only its class and that class's children
   count. In a program's own code, that needs every class in the program. In the
   library, compiled ahead, a program may add children later, so only the first
   kind helps.
2. **Describe the built-in actions.** Each one "doesn't keep it", "keeps it in
   its own object" or "may keep it". One that isn't described counts as "may
   keep it".
3. **Record how it leaves, not only whether.** Each action gets a small summary
   for `me` and each parameter: returned, kept by `me`, or lost. Papers 1, 2
   and 6 work this way.
4. **Let the caller own returned objects.**
5. **Let an object live as long as its container.** If a list stays, so does
   what is only in the list. Things read back out have to be followed too.
6. **Free on some paths only.** An object may leave in the `if` but not in the
   `else`. Without this, Free-Me found 7% less.
7. **Inline small actions that make objects.**

**Not worth it at first:**

- *Guessing, then moving the object if wrong.* It needs a check on stores, and
  has to correct every reference to the moved object.
- *Freeing whole linked structures.* Free-Me's authors say it needs much
  costlier analysis, and a slower `free`.

## Risks

- **A mistake is serious.** The program would use memory that something else
  has.
- **The stack can overflow.** An object made in a loop needs its space reused
  each time around, or the collector. KESO doesn't use the stack when several
  objects from one place are in use together. Recursion is a risk too.
- **It overlaps with a generational collector.** Both help with short-lived
  objects. See [GarbageCollection.md](GarbageCollection.md).

## Not checked

- The papers marked as not read, above all 17.
- Any measurement from a running Quorum program.
- Passing objects between threads.
