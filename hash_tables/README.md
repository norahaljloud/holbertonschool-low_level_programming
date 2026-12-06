# C - Hash Tables

This project covers hash tables in C.

## Learning objectives

- Understand hash functions and their properties.
- Understand how hash tables store key-value pairs.
- Explain collisions and collision handling.
- Understand the advantages and limitations of hash tables.
- Explore common applications of hash tables.

## Data structures

- `hash_node_t`: a node containing a key, value, and next pointer.
- `hash_table_t`: a table containing its size and bucket array.

Collision handling uses separate chaining with linked lists.

## Task 0 - Create a hash table

`0-hash_table_create.c` allocates and initializes a hash table.

The table initially contains no nodes, and all bucket pointers are NULL.
