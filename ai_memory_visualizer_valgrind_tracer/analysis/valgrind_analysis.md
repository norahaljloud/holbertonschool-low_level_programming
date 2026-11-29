# Task 1 — Valgrind & AI Memory Tracer

## 1. Test setup and evidence

The three reports below were captured on **29 November 2026** using **Valgrind 3.26.0 (Memcheck)**. The original source programs from the supplied `hbtn-edu/ai_memory_visualizer_valgrind_tracer` repository were used without changing their code.

The programs were run with these Memcheck options:

```sh
valgrind \
  --tool=memcheck \
  --leak-check=full \
  --show-leak-kinds=all \
  --track-origins=yes \
  --errors-for-leak-kinds=all \
  --error-exitcode=99 \
  --log-file=PROGRAM.valgrind.txt \
  ./PROGRAM
```

The Makefile's warning policy includes `-Werror`. The supplied `aliasing_example.c` intentionally reads and writes an allocation after it has been freed, and GCC warns about that code. To compile the intentional-bug example without editing it, the test build downgraded only the `use-after-free` diagnostic using `-Wno-error=use-after-free`; the diagnostic remained visible.

The captured program exit statuses were:

| Program | Captured exit status | Memcheck error summary |
|---|---:|---|
| `stack_example` | 0 | 0 errors from 0 contexts |
| `heap_example` | 99 | 1 error from 1 context (the definite leak) |
| `aliasing_example` | 99 | 3 errors from 3 contexts (invalid reads/writes) |

**Exit-status note:** `99` is the value explicitly configured by `--error-exitcode=99`. It means Memcheck found an error under these options. It does not, by itself, mean the C program crashed or received a segmentation fault. The saved standard output for `aliasing_example` shows that it continued printing after the invalid accesses. The saved `stack_example` run completed with status 0.

## 2. `stack_example.c` — clean stack/recursion baseline

### Captured report

```text
HEAP SUMMARY:
    in use at exit: 0 bytes in 0 blocks
    total heap usage: 1 allocs, 1 frees, 4,096 bytes allocated

All heap blocks were freed -- no leaks are possible
ERROR SUMMARY: 0 errors from 0 contexts
```

### Interpretation

Memcheck did not report an invalid read, invalid write, use-after-free, uninitialized-value use, or memory leak in this run.

The source code does not call `malloc` or `free`. Its important objects are automatic local variables in `walk_stack` and `dump_frame`. The recursive calls to `walk_stack(0, 3)` create separate active function invocations for depths 0, 1, 2, and 3. Each invocation has its own `depth`, `max_depth`, and `marker` objects. The value of `marker` is respectively 0, 10, 20, and 30.

Each call to `dump_frame` creates its own automatic `local_int`, `local_buf`, and `p_local`. The captured output shows that, within each `dump_frame` invocation, `p_local` has the same address as `&local_int`. This pointer refers to that invocation's local integer while the invocation is active. `dump_frame` does not return the pointer or retain it after returning, so the example does not use it after the local object's lifetime ends.

The captured output enters depths 0, 1, 2, and 3, then prints exit states for depths 3, 2, 1, and 0. This is the last-in, first-out return order of recursive calls. The exact addresses printed in this run are observations, not portable constants; the C language does not guarantee a particular numeric ordering of stack addresses.

`local_buf[0]` and `local_buf[1]` are initialized. Elements 2 through 15 are not initialized, but the program does not read them. Therefore, their mere existence does not generate an uninitialized-value diagnostic in this report. No uninitialized-value error was captured.

The heap summary includes one 4,096-byte allocation and its matching free, with zero bytes remaining at exit. The source contains no explicit application allocation; regardless of the origin of that matched runtime/library allocation, the relevant Memcheck result is that no heap block remained outstanding and the error summary was zero.

**Conclusion:** the stack example validates the Task 0 stack-frame map. It is a clean baseline in this captured run; it does not demonstrate a heap leak or invalid access.

## 3. `heap_example.c` — definitely lost allocation

### Captured report

```text
HEAP SUMMARY:
    in use at exit: 6 bytes in 1 blocks
    total heap usage: 5 allocs, 4 frees, 4,138 bytes allocated

6 bytes in 1 blocks are definitely lost in loss record 1 of 1
    at malloc (vg_replace_malloc.c:447)
    by person_new (heap_example.c:21)
    by main (heap_example.c:51)

LEAK SUMMARY:
    definitely lost: 6 bytes in 1 blocks
    indirectly lost: 0 bytes in 0 blocks
    possibly lost: 0 bytes in 0 blocks
    still reachable: 0 bytes in 0 blocks
    suppressed: 0 bytes in 0 blocks

ERROR SUMMARY: 1 errors from 1 contexts
```

### Identify the leaked object

The report points to the `malloc(len + 1)` allocation for `p->name` in `person_new`, at `heap_example.c:21`. The allocation was reached from `main` at line 51, where the Alice `Person` is created with the name `"Alice"`.

The string contains five characters plus the terminating null byte, so its requested allocation is **6 bytes**. This matches Valgrind's report exactly.

Each successful `person_new` call allocates two separate heap objects:

1. A `Person` structure.
2. A separate character buffer for that person's name.

For Bob, `main` frees `bob->name` and then frees `bob`. For Alice, `main` calls `person_free_partial(alice)`. That helper frees only the `Person` structure (`free(p)`). It does not free `p->name` first. When the structure is freed, the only stored pointer to Alice's name buffer is lost. The 6-byte character allocation remains allocated but unreachable: this is a **definitely lost memory leak caused by lost ownership**.

The leaked object is **Alice's name buffer, not the Alice `Person` structure**. The `Person` structure is released; the separately allocated string is not. There is no reported invalid read or invalid write in this program's report.

### Why the classification is “definitely lost”

Memcheck uses “definitely lost” when it cannot find a pointer to the block at process exit. The program freed the structure that held the pointer to Alice's name without first freeing the name. Consequently, the program has no remaining pointer from which it can release that 6-byte allocation.

**Conclusion:** the cleanup routine does not release all resources owned by the `Person`. The correct ownership order would be to release `p->name` before releasing `p`, but this task asks for analysis, not source modification.

## 4. `aliasing_example.c` — use-after-free

### Allocation and aliasing state

`make_numbers(5)` allocates one array of five integers. On the tested environment, `sizeof(int)` is 4, so the allocation is 20 bytes. The function initializes the elements to:

| Index | Value | Byte offset from allocation start |
|---:|---:|---:|
| 0 | 0 | 0 |
| 1 | 11 | 4 |
| 2 | 22 | 8 |
| 3 | 33 | 12 |
| 4 | 44 | 16 |

After `b = a`, both pointer variables refer to the same single allocation. The assignment copies a pointer value; it does not allocate or copy a second array.

The captured standard output confirms that `a` and `b` printed the same address before the deallocation: `0x4a92080`. This address is specific to the captured run and should not be hard-coded into reasoning.

### Captured Memcheck diagnostics

**Error 1 — invalid read, `aliasing_example.c:42`**

```text
Invalid read of size 4
    at main (aliasing_example.c:42)
Address 0x4a92088 is 8 bytes inside a block of size 20 free'd
    by free (vg_replace_malloc.c:990)
    by main (aliasing_example.c:38)
Block was alloc'd
    by malloc (vg_replace_malloc.c:447)
    by make_numbers (aliasing_example.c:12)
    by main (aliasing_example.c:30)
```

This is the read of `b[2]` after `free(a)`. The address is 8 bytes after the base of the 20-byte block, which is the third integer (`index 2`). The allocation was freed at line 38. Because `b` was an alias of `a`, freeing through `a` ended the lifetime of the array that `b` also referred to. Reading `b[2]` is therefore a **use-after-free / invalid read**.

**Error 2 — invalid write, `aliasing_example.c:44`**

```text
Invalid write of size 4
    at main (aliasing_example.c:44)
Address 0x4a9208c is 12 bytes inside a block of size 20 free'd
    by free (vg_replace_malloc.c:990)
    by main (aliasing_example.c:38)
```

This is the assignment `b[3] = 1234`. The address is 12 bytes after the allocation base, corresponding to the fourth integer (`index 3`). The target array had already been freed. This is a **use-after-free / invalid write**.

**Error 3 — invalid read, `aliasing_example.c:45`**

```text
Invalid read of size 4
    at main (aliasing_example.c:45)
Address 0x4a9208c is 12 bytes inside a block of size 20 free'd
    by free (vg_replace_malloc.c:990)
    by main (aliasing_example.c:38)
```

This is the subsequent read of `b[3]` when the program prints the value. It uses the same freed array element and is another **use-after-free / invalid read**.

### Why the program did not necessarily crash

The captured standard output shows `b[2]` printing as `22` and `b[3]` printing as `1234` after the free. This does not make either access valid. A memory allocator may leave the old bytes unchanged for a time, and the freed block may not yet have been reused. The C program nevertheless accesses an object whose allocated lifetime has ended. The behavior is undefined; it can appear to work, produce unexpected data, corrupt allocator state, or crash on another run.

The report's heap summary says that all heap blocks were freed and that no leaks were possible. That is consistent with the fact that the one application array was explicitly freed. A use-after-free is an invalid access to an already-freed allocation; it is not a memory leak. The report records **3 errors from 3 contexts**, with no outstanding heap block at exit.

### Pointer-value caveat

The source also prints `b` after `free(a)`. That line did not produce one of the three Memcheck diagnostics in this run. This absence should not be taken as proof that evaluating a pointer to freed storage is safe. CERT C MEM30-C explains that evaluating or accessing a pointer into deallocated storage is undefined behavior. Memcheck's three reported contexts here correspond to the actual invalid array reads and write shown above; a tool report is not a complete proof that every C-language rule was obeyed.

**Conclusion:** the root cause is aliasing combined with incorrect lifetime reasoning. `b = a` creates a second pointer to the same allocation, not a second owner or an independent copy. `free(a)` releases the shared allocation, so subsequent uses through `b` are invalid.

## 5. Uninitialized-memory findings

No uninitialized-value diagnostic appears in any of the three captured Valgrind logs.

In `stack_example.c`, `local_buf[2]` through `local_buf[15]` are not initialized, but the program only reads `local_buf[0]` in its output. An uninitialized object that is never used does not, by itself, establish that Memcheck should report an uninitialized-value use.

The reports for `heap_example.c` and `aliasing_example.c` contain a definite leak and invalid read/write diagnostics respectively; they do not contain “Use of uninitialised value” or “Conditional jump or move depends on uninitialised value(s)” messages.

This section describes only the supplied logs and these program paths. It does not claim that Valgrind can detect every possible uninitialized use in every program.

## 6. AI explanation reviewed and corrected

### Misleading explanation

An AI-assisted first-pass explanation could incorrectly identify the 6-byte leak as the Alice `Person` structure because the structure is the object passed to `person_free_partial(alice)`.

### Correction using the evidence

The Valgrind allocation trace identifies the leaking allocation at `person_new (heap_example.c:21)`, which is the separate `malloc(len + 1)` for the `name` buffer. It also shows the call from `main (heap_example.c:51)`, the creation of Alice. The `Person` structure is a different allocation. The cleanup helper frees that structure but does not free its `name` member first. Therefore, the leaked object is Alice's **6-byte name string**, not the `Person` structure.

A second possible misinterpretation is that exit status 99 proves a segmentation fault. That is incorrect for these runs: the command explicitly configured `--error-exitcode=99`, and the captured program output shows that `aliasing_example` continued to print. The status communicates that Memcheck found errors, not that the process necessarily crashed.

These corrections illustrate why AI output must be checked against the allocation stack trace, deallocation line, source code, and actual standard output.

## 7. Summary table

| Program | Valgrind finding | Specific object / location | Memory explanation |
|---|---|---|---|
| `stack_example` | 0 errors; 0 bytes in use at exit | Automatic locals in recursive `walk_stack` and `dump_frame` frames | Each frame has separate local objects. The pointer to `local_int` is used only during the corresponding `dump_frame` call. No invalid access or leak was reported. |
| `heap_example` | 6 bytes definitely lost in 1 block | Alice's name buffer; allocated at `heap_example.c:21`, from `main` line 51 | The helper frees Alice's `Person` structure but not its separately allocated `name` buffer. The only pointer to the name is lost with the structure. |
| `aliasing_example` | 3 errors: 2 invalid reads and 1 invalid write | One 20-byte `int[5]` allocation; allocated at `aliasing_example.c:12`, freed at line 38 | `a` and `b` alias the same allocation. Reading `b[2]`, writing `b[3]`, and reading `b[3]` after the free are use-after-free operations. |

## 8. References

- Valgrind Memcheck Manual — illegal reads/writes and leak kinds: https://valgrind.org/docs/manual/mc-manual.html
- SEI CERT C Coding Standard, MEM30-C — Do not access freed memory: https://cmu-sei.github.io/secure-coding-standards/sei-cert-c-coding-standard/rules/memory-management-mem/mem30-c/
- Task 0 file in this project: `analysis/memory_maps.md`
- Supplied example source repository: https://github.com/hbtn-edu/ai_memory_visualizer_valgrind_tracer

## Final conclusion

The reports match the source-level memory model. `stack_example` completes with no Memcheck errors. `heap_example` loses the separately allocated six-byte Alice name string because its containing structure is freed without first freeing the string. `aliasing_example` creates two aliases to one array, frees that array through `a`, and then performs two invalid reads and one invalid write through `b`. The fact that the program printed old-looking values and did not visibly crash does not make those accesses valid. No uninitialized-value warning was captured in these particular runs.
