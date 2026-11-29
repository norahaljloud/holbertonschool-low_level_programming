# Task 0 — AI Memory Visualizer

## Scope

This analysis is based on the supplied programs:

- Required: `stack_example.c`
- Required: `aliasing_example.c`
- Optional extra analysis: `heap_example.c`

The task asks for normal execution without Valgrind. The programs were reviewed and the provided Makefile build was attempted. No source program was modified.

## Build and normal-run observations

The Makefile uses:

```sh
-Wall -Wextra -Werror -pedantic -std=gnu89 -g
```

The default `make all` build stopped at `aliasing_example.c` in the validation environment. GCC diagnosed the deliberate pointer use after `free(a)` and, because `-Werror` is enabled, converted the warning into an error.

To run the intentionally unsafe example without changing its source, the build was repeated with this additional flag:

```sh
-Wno-error=use-after-free
```

This downgrades that specific diagnostic to a warning; the other warnings remain errors. It does not make the program safe and does not remove the bug. The adjusted build completed.

Normal execution observations:

- `stack_example` entered recursion at depths 0, 1, 2, and 3, then printed exit states in reverse order: 3, 2, 1, 0.
- At each depth, `local_int` was 100 plus the depth, and `p_local` had the same address as `&local_int`.
- `aliasing_example` printed equal pointer values for `a` and `b` before the deallocation. In the validation run it continued after the invalid read/write, but the value read after deallocation was not meaningful or predictable.
- The optional `heap_example` ran and exposed a separate ownership mistake: the Alice name allocation is not released.

Addresses and the apparent result of an invalid memory access are run- and environment-dependent. They must not be treated as fixed values.

## 1. Stack and recursive frames — stack_example.c

### Objects and storage duration

The program calls `walk_stack(0, 3)`. Each recursive call has its own function invocation and its own automatic objects:

- Parameters `depth` and `max_depth`.
- Local variable `marker`, initialized to `depth * 10`.

For each call to `walk_stack`, `dump_frame` is called once on entry and once after the recursive call returns. Each invocation of `dump_frame` creates its own automatic objects:

- `local_int`, initialized to `100 + depth`.
- `local_buf[16]`, a 16-byte local array.
- `p_local`, a local pointer initialized to the address of that invocation's `local_int`.
- The parameters `label` and `depth`.

These automatic objects normally reside in stack frames on the target platform. Their lifetimes are limited to their respective function invocations. Returning from a function ends the lifetime of its automatic objects. The bytes may remain physically present temporarily, but the objects are no longer valid to access.

### Entry and recursion timeline

| Point | Active walk_stack frames | marker values | dump_frame state |
|---|---|---|---|
| Start | depth 0 | 0 | Not active |
| Enter depth 0 | 0 | 0 | A temporary dump_frame has local_int = 100 and local_buf[0] = 'A' |
| Enter depth 1 | 0, 1 | 0, 10 | A temporary dump_frame has local_int = 101 and local_buf[0] = 'B' |
| Enter depth 2 | 0, 1, 2 | 0, 10, 20 | A temporary dump_frame has local_int = 102 and local_buf[0] = 'C' |
| Enter depth 3 | 0, 1, 2, 3 | 0, 10, 20, 30 | A temporary dump_frame has local_int = 103 and local_buf[0] = 'D' |
| Unwind depth 3 | 0, 1, 2, 3 until return | 0, 10, 20, 30 | Exit dump_frame for depth 3 |
| Unwind depth 2 | 0, 1, 2 until return | 0, 10, 20 | Exit dump_frame for depth 2 |
| Unwind depth 1 | 0, 1 until return | 0, 10 | Exit dump_frame for depth 1 |
| Unwind depth 0 | 0 until return | 0 | Exit dump_frame for depth 0 |

At the deepest point, four `walk_stack` invocations are active. A `dump_frame` invocation is temporary: it returns before the next recursive `walk_stack` call is made. During the entry print for depth 3, for example, the active call chain contains the four `walk_stack` frames plus the temporary `dump_frame` frame.

The recursive calls do not share one `marker`. Each invocation has a separate `marker` object and retains its value while deeper calls execute. When the deepest call returns, the depth-2 invocation resumes with its own `marker`, then depth 1, then depth 0.

### Pointer and array map inside one dump_frame call

For a call with depth 2:

```text
Temporary dump_frame activation (automatic storage)
+-------------------------------+
| local_int = 102               | <--- object in this invocation
| p_local ----------------------+----+
| local_buf[16]                 |    |
|   [0] = 'C'                   |    |
|   [1] = '\0'                  |    |
|   [2..15] not initialized     |    |
+-------------------------------+    |
                                     |
                                     +----> &local_int
```

The equality of `p_local` and `&local_int` is intentional: the pointer aliases the local integer in the same active `dump_frame` invocation. It does not point to heap memory. It is valid only while that invocation is active. The function does not return `p_local` or store it elsewhere, so no dangling pointer is used by this example.

Only `local_buf[0]` and `local_buf[1]` are initialized. The remaining elements are not initialized, but this program does not read them.

The string literals `"enter"` and `"exit"` have static storage duration; the `label` parameter is an automatic pointer parameter that points to one of those literals.

### Stack example conclusion

- No call to `malloc` or `free` occurs in this program.
- The recursive calls create distinct automatic objects.
- Entry output is top-down; exit output is bottom-up because calls return in last-in, first-out order.
- The numeric pointer addresses are observations from one run only. Stack layout and address direction are implementation-dependent; the C language does not promise that deeper frames have numerically smaller addresses.

## 2. Pointer aliasing and use-after-free — aliasing_example.c

### Allocation in make_numbers

In `main`, `a` and `b` are automatic pointer variables initially set to `NULL`. The integer `n` is 5.

`make_numbers(5)` creates its own temporary stack frame. Inside that function:

1. Automatic pointer variable `arr` starts as `NULL`.
2. `malloc(5 * sizeof(int))` requests one heap allocation large enough for five integers.
3. The loop initializes the array to 0, 11, 22, 33, and 44.
4. The pointer value is returned to `main`.

When `make_numbers` returns, its local pointer variable `arr` reaches the end of its lifetime. The heap allocation does not disappear: it remains allocated, and the returned pointer value is assigned to `a` in `main`.

### Aliasing before free

After:

```c
b = a;
```

the pointer value is copied. The allocated array is not copied. Both pointer variables designate the same first element of the same five-integer heap allocation.

```text
main stack                         heap
+-------------+                    +--------------------------+
| a -----------+------------------->| int[0] = 0               |
+-------------+                    | int[1] = 11              |
| b -----------+------------------->| int[2] = 22              |
+-------------+                    | int[3] = 33              |
| n = 5       |                    | int[4] = 44              |
+-------------+                    +--------------------------+
             a and b alias the same allocation
```

This is aliasing, not two independent arrays. The allocation has one lifetime even though two pointer variables refer to it.

### After free(a)

The call:

```c
free(a);
```

is a valid deallocation operation because `a` was returned by `malloc` and has not previously been freed. It ends the lifetime of the allocated array.

Every pointer that referred into that allocation is now invalid. In particular, `b` is not a second owner and does not keep the allocation alive. Under the C rules, the value of a pointer to an object becomes indeterminate when that object's lifetime ends. Therefore, the program must not evaluate `b`, dereference it, print it, or use it in another expression after this deallocation.

The source nevertheless does all of the following after `free(a)`:

- Passes `b` to `printf` as a pointer value.
- Reads `b[2]`.
- Writes `b[3] = 1234`.
- Reads `b[3]` again for printing.

The array object no longer exists. The read is an invalid read/use-after-free; the assignment is an invalid write/use-after-free. The later read for printing is invalid as well. These operations have undefined behavior.

A run may crash, print an old-looking value, print a changed value, corrupt allocator metadata, or appear to finish normally. None of those outcomes makes the accesses valid. In the validation run, the program completed, but the value obtained from `b[2]` after the free was not reliable.

### Ownership and the correct mental model

- The heap block is the resource that must be released exactly once.
- `a` is the pointer used to release it in this program.
- `b` is an alias; it is not an independent copy of the allocated array.
- Calling `free(a)` releases the allocation, not just the local variable named `a`.
- Setting a pointer variable to `NULL` after freeing it can protect later use of that particular variable, but it does not update other aliases. The safe design is to prevent all aliases from being used after the owner releases the allocation.

## 3. Optional extra — heap_example.c

This program demonstrates nested heap allocations and an incomplete cleanup function.

### Allocation map

Each call to `person_new` performs two separate allocations:

1. A heap block for one `Person` structure.
2. A separate heap block for the name string.

The `Person *p`, `len`, and `i` variables inside `person_new` are automatic local variables. The returned structure and its name buffer are heap allocations and remain alive after `person_new` returns.

On successful creation, `main` has two automatic pointer variables:

```text
main stack                          heap (four separate allocations)
+----------------+                 +-----------------------------+
| alice ----------+---------------->| Person for Alice            |
+----------------+                 |   name ----------------------+----+
| bob ------------+--------------->| Person for Bob              |    |
+----------------+                 |   name ----------------------+--+ |
                                   +-----------------------------+  | |
                                                                    | |
                                   +-----------------------------+  | |
                                   | Alice name buffer: "Alice\0" |<-+ |
                                   +-----------------------------+    |
                                   +-----------------------------+    |
                                   | Bob name buffer: "Bob\0"    |<---+
                                   +-----------------------------+
```

The diagram shows ownership relationships, not guaranteed physical address order or adjacency.

### Cleanup analysis

For Bob, the program executes:

```c
free(bob->name);
free(bob);
```

This correctly releases the separately allocated name buffer and then the structure that contained its pointer member.

For Alice, the program calls:

```c
person_free_partial(alice);
```

However, `person_free_partial` only calls `free(p)`. It does not first call `free(p->name)`. Consequently:

- The Alice `Person` structure is released.
- The separate Alice name allocation remains allocated.
- The only pointer to that name was stored in the released structure, so the program loses access to the allocation.
- The Alice name buffer is leaked. Its requested size is six bytes for the five letters plus the terminating null byte.

The helper's name is misleading: it frees only the structure, not all memory owned by that structure. Correct cleanup must release the nested name allocation before releasing the structure.

## 4. AI explanation reviewed and corrected

### Incorrect or misleading AI-generated explanation considered during review

> The program crashes at `free(a)` because that statement immediately causes a segmentation fault.

### Correction

That statement is misleading. In this program, `a` is the pointer returned by a successful `malloc` call and has not been freed earlier. Calling `free(a)` is the valid operation that ends the allocation's lifetime. The invalid operations occur afterward, when the code evaluates the now-invalid alias `b`.

The normal run in this validation environment continued beyond `free(a)`, which demonstrates why a use-after-free bug cannot be diagnosed only by asking whether the program visibly crashed. Undefined behavior is not required to cause an immediate segmentation fault. The source-level lifetime analysis identifies the bug even when a particular run appears to work.

This correction is consistent with CERT C MEM30-C: do not evaluate or access memory through a pointer after the allocation has been deallocated.

## 5. Key distinctions

| Concept | Meaning in these examples |
|---|---|
| Stack / automatic storage | Local variables and parameters whose lifetimes are tied to function execution, such as `marker`, `local_int`, `a`, and `b` |
| Heap / allocated storage | Memory requested using `malloc`, such as the integer array and the `Person` structures and name buffers |
| Pointer aliasing | Two or more pointer variables refer to the same object; `a` and `b` do this after `b = a` |
| Dangling pointer | A pointer referring to storage whose allocated object's lifetime has ended |
| Use-after-free | Evaluating or accessing an allocation after it has been deallocated |
| Memory leak | An allocation remains live but the program has lost the pointer needed to release it; the Alice name buffer is an example |

## 6. References

- Supplied source repository: https://github.com/hbtn-edu/ai_memory_visualizer_valgrind_tracer
- Valgrind User Manual — Memcheck detects illegal accesses, accesses after free, and memory leaks: https://valgrind.org/docs/manual/mc-manual.html
- SEI CERT C Coding Standard, MEM30-C — Do not access freed memory: https://cmu-sei.github.io/secure-coding-standards/sei-cert-c-coding-standard/rules/memory-management-mem/mem30-c/

## Final conclusion

The stack example demonstrates separate automatic objects and last-in, first-out function return order. The aliasing example demonstrates that copying a pointer does not copy the allocation, and freeing one alias invalidates every alias to that allocation. The optional heap example demonstrates that freeing a structure does not automatically free a separately allocated pointer member. Correct memory reasoning must track each object's storage, lifetime, aliases, and cleanup responsibility—not just the variable names.
