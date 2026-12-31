/*
    Tests the garbage collector without the Quorum compiler. It outputs a line
    for each test, and then how many were wrong. See "Testing" in
    Notes/GarbageCollection.md for how to run it.

    It keeps references the way that compiled programs have to, with
    KEEP_REFERENCE, because the optimizer can hide any others.
*/
#include "SystemActions.h"

/* The same as BLOCK_SIZE in Slots.c, which this file can't see. */
#define BLOCK_START 16384

#ifdef __wasm__
/* In Runtime.js. */
void Quorum_Output_Integer(int value);
#else
int printf(const char *format, ...);
#endif

/* Collecting each time something is made is slow, so there is less to make. */
#ifdef CHECK_MEMORY
#define SCALE 1
#else
#define SCALE 100
#endif

#define MEGABYTE (1024.0 * 1024.0)

static int wrongCount;
static int testCount;

static void Report(const char *name, int isCorrect) {
    testCount++;
    if (!isCorrect) {
        wrongCount++;
    }
#ifdef __wasm__
    /* Outputs the test's number, or its negative if the test is wrong. */
    (void) name;
    Quorum_Output_Integer(isCorrect ? testCount : -testCount);
#else
    printf("%s: %s\n", isCorrect ? "correct" : "WRONG", name);
#endif
}

/* ---- The classes used by the tests ---- */

typedef struct Pair {
    const ClassDescription *description;
    struct Pair *left;
    int number;
    struct Pair *right;
} Pair;

static const struct {
    unsigned int size;
    unsigned int referenceCount;
    unsigned int dataCount;
    unsigned int places[2];
} pairDescription = {
    sizeof(Pair), 2, 0, { __builtin_offsetof(Pair, left), __builtin_offsetof(Pair, right) }
};

#define LINK_COUNT 400
/* Too large for a slot, and holds references. */
typedef struct {
    const ClassDescription *description;
    Pair *links[LINK_COUNT];
} Table;

static struct {
    unsigned int size;
    unsigned int referenceCount;
    unsigned int dataCount;
    unsigned int places[LINK_COUNT];
} tableDescription;

static Pair *MakePair(int number) {
    Pair *pair = Quorum_Make_Object((const ClassDescription *) &pairDescription);
    pair->number = number;
    return pair;
}

static void SetLeft(Pair *pair, Pair *value) {
    Quorum_Store_Reference(pair, (void **) &pair->left, value);
}

static void SetRight(Pair *pair, Pair *value) {
    Quorum_Store_Reference(pair, (void **) &pair->right, value);
}

/* Numbers that look random, but are the same in every run. */
static unsigned int randomState = 12345;
static unsigned int GetRandom(unsigned int limit) {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return randomState % limit;
}

/* Overwrites old frames, so that references left behind on the stack don't
   keep objects that the tests expect to be freed. */
static __attribute__((noinline)) void ClearOldFrames(void) {
    volatile char unused[8192];
    for (unsigned int i = 0; i < sizeof(unused); i++) {
        unused[i] = 0;
    }
}

/* ---- Tests ---- */

/* Fills every size with its own number, then checks that nothing overlapped. */
static __attribute__((noinline)) void TestSizes(void) {
#define SIZE_LIMIT 2600
#define SIZE_STEP 7
#define SIZE_TEST_COUNT (SIZE_LIMIT / SIZE_STEP)
    void *volatile made[SIZE_TEST_COUNT];
    int areZero = 1;
    int areAligned = 1;
    int areKept = 1;
    for (int i = 0; i < SIZE_TEST_COUNT; i++) {
        made[i] = 0;
    }
    for (int i = 0; i < SIZE_TEST_COUNT; i++) {
        unsigned char *text = Quorum_Make_Text(i * SIZE_STEP);
        made[i] = text;
        areAligned &= (__UINTPTR_TYPE__) text % sizeof(double) == 0;
        for (int b = 0; b < i * SIZE_STEP; b++) {
            areZero &= text[b] == 0;
            text[b] = (unsigned char) (i + 1);
        }
    }
    Quorum_Collect();
    for (int i = 0; i < SIZE_TEST_COUNT; i++) {
        unsigned char *text = made[i];
        for (int b = 0; b < i * SIZE_STEP; b++) {
            areKept &= text[b] == (unsigned char) (i + 1);
        }
    }
    Report("new memory is zeros", areZero);
    Report("new memory starts at a multiple of 8", areAligned);
    Report("texts of every size keep their contents", areKept);
}

static __attribute__((noinline)) Pair *MakeTree(int depth) {
    KEEP_REFERENCE(tree, MakePair(depth));
    if (depth > 0) {
        KEEP_REFERENCE(left, MakeTree(depth - 1));
        KEEP_REFERENCE(right, MakeTree(depth - 1));
        SetLeft(tree, left);
        SetRight(tree, right);
    }
    return tree;
}

static int CountTree(Pair *tree, int depth) {
    if (tree == 0 || tree->number != depth) {
        return 0;
    }
    return depth == 0 ? 1 : 1 + CountTree(tree->left, depth - 1) + CountTree(tree->right, depth - 1);
}

static __attribute__((noinline)) void TestTrees(void) {
#define TREE_DEPTH 8
    KEEP_REFERENCE(kept, MakeTree(TREE_DEPTH));
    for (int i = 0; i < 20 * SCALE; i++) {
        MakeTree(TREE_DEPTH - 2);
    }
    Quorum_Collect();
    Report("a tree is kept while others are made", CountTree(kept, TREE_DEPTH) == (2 << TREE_DEPTH) - 1);
}

static __attribute__((noinline)) Pair *MakePairAndGetMiddle(int number) {
    return (Pair *) &MakePair(number)->right;
}

static __attribute__((noinline)) char *MakeLargeAndGetMiddle(void) {
    char *large = Quorum_Make_Text(100000);
    large[99999] = 42;
    return large + 50000;
}

static __attribute__((noinline)) void TestMiddleAddresses(void) {
    KEEP_REFERENCE(middle, MakePairAndGetMiddle(77));
    KEEP_REFERENCE(largeMiddle, MakeLargeAndGetMiddle());
    ClearOldFrames();
    for (int i = 0; i < 100; i++) {
        MakePair(i);
        if (i % 10 == 0) {
            Quorum_Make_Text(100000);
        }
    }
    Quorum_Collect();
    for (int i = 0; i < 100; i++) {
        MakePair(-1);
    }
    Pair *pair = (Pair *) ((char *) middle - __builtin_offsetof(Pair, right));
    Report("an address in the middle keeps an object", pair->number == 77);
    Report("an address in the middle keeps large text", ((char *) largeMiddle)[49999] == 42);
}

static __attribute__((noinline)) void TestLargeObject(void) {
    tableDescription.size = sizeof(Table);
    tableDescription.referenceCount = LINK_COUNT;
    for (int i = 0; i < LINK_COUNT; i++) {
        tableDescription.places[i] = __builtin_offsetof(Table, links) + i * sizeof(Pair *);
    }
    KEEP_REFERENCE(kept, Quorum_Make_Object((const ClassDescription *) &tableDescription));
    for (int i = 0; i < LINK_COUNT; i++) {
        Pair *pair = MakePair(i);
        Quorum_Store_Reference(kept, (void **) &((Table *) kept)->links[i], pair);
        Quorum_Make_Object((const ClassDescription *) &tableDescription);
    }
    Quorum_Collect();
    int areKept = 1;
    for (int i = 0; i < LINK_COUNT; i++) {
        areKept &= ((Table *) kept)->links[i]->number == i;
    }
    Report("a large object keeps what it refers to", areKept);
}

/* Objects that only searched memory refers to are kept, in a slot and in memory
   too large for one. */
static __attribute__((noinline)) void TestSearchedMemory(void) {
    int isCorrect = 1;
    for (int count = 10; count <= 1000; count *= 10) {
        Pair **list = Quorum_Make_Searched(count * sizeof(Pair *));
        KEEP_REFERENCE(kept, list);
        for (int i = 0; i < count; i++) {
            list[i] = MakePair(i);
        }
        ClearOldFrames();
        Quorum_Collect();
        for (int i = 0; i < count; i++) {
            MakePair(-1);
        }
        for (int i = 0; i < count; i++) {
            isCorrect &= list[i]->number == i;
        }
    }
    Report("searched memory keeps what it refers to", isCorrect);
}

typedef struct {
    const ClassDescription *description;
    ObjectData data;
} WithData;

static const struct {
    unsigned int size;
    unsigned int referenceCount;
    unsigned int dataCount;
    unsigned int places[1];
} withDataDescription = { sizeof(WithData), 0, 1, { __builtin_offsetof(WithData, data) } };

/* A system action's data can be a reference, or a value that looks like one. */
static __attribute__((noinline)) void TestSystemData(void) {
    WithData *object = Quorum_Make_Object((const ClassDescription *) &withDataDescription);
    KEEP_REFERENCE(kept, object);
    object->data.reference = MakePair(5);
    ClearOldFrames();
    Quorum_Collect();
    MakePair(-1);
    int isCorrect = ((Pair *) object->data.reference)->number == 5;

    /* Inside the start of a block, where there are no slots. */
    __UINTPTR_TYPE__ address = (__UINTPTR_TYPE__) object;
    object->data.reference = (void *) (address - address % BLOCK_START);
    Quorum_Collect();
    Report("system actions can keep references and plain values", isCorrect);
}

/* Changes a web of objects at random, beside a plain copy of what each refers
   to. After every round, both have to agree. */
#define NODE_COUNT 300
typedef struct {
    int number;
    int left;
    int right;
} NodeRecord;

static int IsNodeCorrect(Pair *pair, NodeRecord *records, int index) {
    NodeRecord *record = &records[index];
    return pair->number == record->number
        && (record->left < 0 ? pair->left == 0 : pair->left->number == records[record->left].number)
        && (record->right < 0 ? pair->right == 0 : pair->right->number == records[record->right].number);
}

static __attribute__((noinline)) void TestRandomChanges(void) {
    void *volatile nodes[NODE_COUNT];
    NodeRecord records[NODE_COUNT];
    for (int i = 0; i < NODE_COUNT; i++) {
        nodes[i] = 0;
    }
    for (int i = 0; i < NODE_COUNT; i++) {
        nodes[i] = MakePair(i);
        records[i] = (NodeRecord) { i, -1, -1 };
    }
    int nextNumber = NODE_COUNT;
    int isCorrect = 1;
    for (int round = 0; round < 10 * SCALE; round++) {
        for (int change = 0; change < NODE_COUNT; change++) {
            int from = GetRandom(NODE_COUNT);
            int to = GetRandom(NODE_COUNT);
            if (GetRandom(4) == 0) {
                /* Replaces a node, and everything that referred to it. */
                nodes[from] = MakePair(nextNumber);
                records[from] = (NodeRecord) { nextNumber, -1, -1 };
                nextNumber++;
                for (int i = 0; i < NODE_COUNT; i++) {
                    if (records[i].left == from) {
                        SetLeft(nodes[i], nodes[from]);
                    }
                    if (records[i].right == from) {
                        SetRight(nodes[i], nodes[from]);
                    }
                }
            } else if (GetRandom(2) == 0) {
                SetLeft(nodes[from], nodes[to]);
                records[from].left = to;
            } else {
                SetRight(nodes[from], nodes[to]);
                records[from].right = to;
            }
            Quorum_Make_Text(GetRandom(3000));
        }
        if (round % 5 == 0) {
            Quorum_Collect();
        }
        for (int i = 0; i < NODE_COUNT; i++) {
            isCorrect &= IsNodeCorrect(nodes[i], records, i);
        }
    }
    Report("objects changed at random match a copy", isCorrect);
}

static __attribute__((noinline)) Pair *MakeChain(int length) {
    KEEP_REFERENCE(first, 0);
    for (int i = 0; i < length; i++) {
        Pair *pair = MakePair(i);
        SetLeft(pair, first);
        first = pair;
    }
    return first;
}

/* Following references by recursion would overflow the stack here. */
static __attribute__((noinline)) void TestLongChain(void) {
    int length = 10000 * SCALE;
#ifdef CHECK_MEMORY
    length = 2000;
#endif
    KEEP_REFERENCE(first, MakeChain(length));
    Quorum_Collect();
    int count = 0;
    for (Pair *pair = first; pair != 0 && pair->number == length - 1 - count; pair = pair->left) {
        count++;
    }
    Report("a very long chain is kept", count == length);
}

/* Right after a collection, most blocks haven't been swept. Collecting again
   may not confuse the old marks with the new ones. */
static __attribute__((noinline)) void TestCollectingAgain(void) {
    KEEP_REFERENCE(first, MakeChain(2000));
    Quorum_Collect();
    int number = 100000;
    for (Pair *pair = first; pair != 0; pair = pair->left) {
        if (pair->number % 100 == 0) {
            SetRight(pair, MakePair(number + pair->number));
        }
    }
    Quorum_Collect();
    for (int i = 0; i < 4000; i++) {
        MakePair(-1);
    }
    int isCorrect = 1;
    for (Pair *pair = first; pair != 0; pair = pair->left) {
        if (pair->number % 100 == 0) {
            isCorrect &= pair->right->number == number + pair->number;
        }
    }
    Report("collecting twice keeps what was made between", isCorrect);
}

/* An object's number may not change, and no two may share one. */
static __attribute__((noinline)) void TestIdentity(void) {
#define IDENTITY_COUNT 200
    void *volatile made[IDENTITY_COUNT];
    int identities[IDENTITY_COUNT];
    for (int i = 0; i < IDENTITY_COUNT; i++) {
        made[i] = 0;
    }
    for (int i = 0; i < IDENTITY_COUNT; i++) {
        made[i] = MakePair(i);
        identities[i] = Quorum_Get_Identity(made[i]);
    }
    Quorum_Collect();
    int isCorrect = 1;
    for (int i = 0; i < IDENTITY_COUNT; i++) {
        isCorrect &= identities[i] == Quorum_Get_Identity(made[i]);
        for (int j = 0; j < i; j++) {
            isCorrect &= identities[i] != identities[j];
        }
    }
    Report("every object keeps its own identity", isCorrect);
}

/* ---- Tests that memory is freed ---- */

#ifndef NEVER_FREE

static double GetMegabytesFromPlatform(void) {
    return Quorum_Get_Memory_Use().fromPlatform / MEGABYTE;
}

static __attribute__((noinline)) void MakeCycles(int count) {
    for (int i = 0; i < count; i++) {
        KEEP_REFERENCE(first, MakePair(i));
        KEEP_REFERENCE(second, MakePair(i));
        SetLeft(first, second);
        SetLeft(second, first);
    }
}

static __attribute__((noinline)) void TestCycles(void) {
    ClearOldFrames();
    Quorum_Collect();
    MemorySize before = Quorum_Get_Memory_Use().inUse;
    MakeCycles(1000 * SCALE);
    ClearOldFrames();
    Quorum_Collect();
    MemorySize after = Quorum_Get_Memory_Use().inUse;
    /* Old addresses on the stack may keep a few. */
    Report("objects that refer to each other are freed", after < before + 50 * sizeof(Pair));
}

static __attribute__((noinline)) void *HideReferencesInText(int count) {
    KEEP_REFERENCE(text, Quorum_Make_Text(count * sizeof(void *)));
    for (int i = 0; i < count; i++) {
        ((void **) text)[i] = MakePair(i);
    }
    return text;
}

static __attribute__((noinline)) void TestTextIsNotSearched(void) {
    int count = 200;
    ClearOldFrames();
    Quorum_Collect();
    MemorySize before = Quorum_Get_Memory_Use().inUse;
    KEEP_REFERENCE(text, HideReferencesInText(count));
    ClearOldFrames();
    Quorum_Collect();
    MemorySize added = Quorum_Get_Memory_Use().inUse - before;
    Report("text isn't searched for references", added < count * sizeof(void *) + count * sizeof(Pair) / 2);
}

static __attribute__((noinline)) void TestShortTexts(void) {
    for (int i = 0; i < 5000 * SCALE; i++) {
        Quorum_Make_Text(26);
    }
#ifndef CHECK_MEMORY
    for (int i = 0; i < 5000000; i++) {
        Quorum_Make_Text(26);
    }
#endif
    Report("many short texts need little memory", GetMegabytesFromPlatform() < 60);
}

/* Makes a new text for each character, as joining in a loop does. */
static __attribute__((noinline)) void TestGrowingText(void) {
    int length = 300 * SCALE;
    KEEP_REFERENCE(text, Quorum_Make_Text(2));
    for (int i = 2; i <= length; i++) {
        char *longer = Quorum_Make_Text(i * 2);
        __builtin_memcpy(longer, text, (i - 1) * 2);
        longer[i * 2 - 1] = (char) i;
        text = longer;
    }
    int isCorrect = 1;
    for (int i = 2; i <= length; i++) {
        isCorrect &= ((char *) text)[i * 2 - 1] == (char) i;
    }
    Report("a text that grows keeps its contents", isCorrect);
    Report("a text that grows needs little memory", GetMegabytesFromPlatform() < 100);
}

#ifndef CHECK_MEMORY
/* Ends objects in blocks that haven't been swept since the last collection. */
static __attribute__((noinline)) void TestEndingBeforeSweeping(void) {
    int length = 300000;
    KEEP_REFERENCE(first, MakeChain(length));
    Quorum_Collect();
    MemoryUse before = Quorum_Get_Memory_Use();
    while (first != 0) {
        Pair *next = ((Pair *) first)->left;
        Quorum_End_Object(first);
        first = next;
    }
    first = MakeChain(length);
    MemoryUse after = Quorum_Get_Memory_Use();
    Report("ended objects leave room for others", after.fromPlatform == before.fromPlatform
        && after.collections == before.collections);
}

/* Blocks that empty have to be usable for other sizes. */
static __attribute__((noinline)) void TestReusingBlocks(void) {
    MakeChain(60 * MEGABYTE / sizeof(Pair));
    ClearOldFrames();
    Quorum_Collect();
    double before = GetMegabytesFromPlatform();
    for (int size = 48; size <= 2048; size += 100) {
        for (double made = 0; made < 30 * MEGABYTE; made += size) {
            Quorum_Make_Text(size);
        }
    }
    Report("empty blocks are used for other sizes", GetMegabytesFromPlatform() < before + 5);
}
#endif

static __attribute__((noinline)) void TestEndingEarly(void) {
    ClearOldFrames();
    Quorum_Collect();
    MemoryUse before = Quorum_Get_Memory_Use();
    KEEP_REFERENCE(kept, MakePair(5));
    int count = 10000 * SCALE;
#ifdef CHECK_MEMORY
    count = 1000;
#endif
    for (int i = 0; i < count; i++) {
        Pair *pair = MakePair(i);
        void *large = 0;
        if (i % 100 == 0) {
            large = Quorum_Make_Text(50000);
        }
        Quorum_End_Object(pair);
        Quorum_End_Object(large);
    }
    MemoryUse after = Quorum_Get_Memory_Use();
    Report("ending objects early leaves the others", ((Pair *) kept)->number == 5);
    Report("ending objects early frees them", after.inUse < before.inUse + 10 * sizeof(Pair));
#ifndef CHECK_MEMORY
    Report("ending objects early avoids collections", after.collections == before.collections);
#endif
    int onStack = 0;
    Quorum_End_Object(&onStack);
    Quorum_End_Object(0);
    Report("ending an object on the stack does nothing", onStack == 0);
}

/* A mistake here would show as an object ending twice, or never. */
static __attribute__((noinline)) void TestEndingAtRandom(void) {
#define ENDING_COUNT 200
    void *volatile made[ENDING_COUNT];
    unsigned int sizes[ENDING_COUNT];
    for (int i = 0; i < ENDING_COUNT; i++) {
        made[i] = 0;
        sizes[i] = 0;
    }
    int isCorrect = 1;
    for (int i = 0; i < 2000 * SCALE; i++) {
        int position = GetRandom(ENDING_COUNT);
        unsigned char *old = made[position];
        for (unsigned int b = 0; b < sizes[position]; b++) {
            isCorrect &= old[b] == (unsigned char) (position + 1);
        }
        made[position] = 0;
        if (GetRandom(2) == 0) {
            Quorum_End_Object(old);
        }
        if (GetRandom(500) == 0) {
            Quorum_Collect();
        }
        sizes[position] = GetRandom(GetRandom(10) == 0 ? 6000 : 300);
        unsigned char *text = Quorum_Make_Text(sizes[position]);
        made[position] = text;
        __builtin_memset(text, position + 1, sizes[position]);
    }
    Report("ending some and collecting others works together", isCorrect);
}

static __attribute__((noinline)) void TestFreeing(void) {
    TestCycles();
    TestTextIsNotSearched();
    TestEndingEarly();
    TestEndingAtRandom();
    TestShortTexts();
    TestGrowingText();
#ifndef CHECK_MEMORY
    TestReusingBlocks();
#endif
}

#else

static void TestFreeing(void) {
}

#endif

static __attribute__((noinline)) void TestEverything(void) {
#if !defined(NEVER_FREE) && !defined(CHECK_MEMORY)
    /* Has to be first, before other tests leave memory that it could use. */
    TestEndingBeforeSweeping();
#endif
    TestSizes();
    TestTrees();
    TestLongChain();
    TestCollectingAgain();
    TestMiddleAddresses();
    TestLargeObject();
    TestSearchedMemory();
    TestSystemData();
    TestRandomChanges();
    TestIdentity();
    TestFreeing();
}

int main(void) {
    Quorum_Start_Collector(__builtin_frame_address(0));
    TestEverything();
#ifdef __wasm__
    Quorum_Output_Integer(wrongCount);
#else
    printf("%d tests, %d wrong\n", testCount, wrongCount);
#endif
    return wrongCount == 0 ? 0 : 1;
}
