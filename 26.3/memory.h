//> Chunks of Bytecode memory-h
#ifndef clox_memory_h
#define clox_memory_h

#include "common.h"
//> Strings memory-include-object
#include "object.h"
//< Strings memory-include-object
#include "table.h" // Challenge 26.3: retainTableValues() takes a Table*

//> Strings allocate
#define ALLOCATE(type, count) \
    (type*)reallocate(NULL, 0, sizeof(type) * (count))
//> free

#define FREE(type, pointer) reallocate(pointer, sizeof(type), 0)
//< free

//< Strings allocate
#define GROW_CAPACITY(capacity) \
    ((capacity) < 8 ? 8 : (capacity) * 2)
//> grow-array

#define GROW_ARRAY(type, pointer, oldCount, newCount) \
    (type*)reallocate(pointer, sizeof(type) * (oldCount), \
        sizeof(type) * (newCount))
//> free-array

#define FREE_ARRAY(type, pointer, oldCount) \
    reallocate(pointer, sizeof(type) * (oldCount), 0)
//< free-array

void* reallocate(void* pointer, size_t oldSize, size_t newSize);
//< grow-array
//> Challenge 14.3 init-allocator-h
// Hardcore mode: must be called exactly once, before anything else
// touches the heap, to set up the single arena reallocate() parcels
// memory out of. This is the ONLY malloc() call in the interpreter.
void initAllocator(size_t arenaSize);
//< Challenge 14.3 init-allocator-h
//> Garbage Collection mark-object-h
void markObject(Obj* object);
//< Garbage Collection mark-object-h
//> Garbage Collection mark-value-h
void markValue(Value value);
//< Garbage Collection mark-value-h
//> Challenge 26.3 ref-count-h
// Reference counting for the "wrapper" Obj types (see memory.c's
// isRefCounted()) that augments -- never replaces -- the mark-sweep
// collector above. retainObject()/retainValue() increment; release*()
// decrement and, on reaching 0, free the object immediately. Safe
// ONLY because every storage location those types can be copied into
// (stack, locals, globals, upvalues, instance fields) retains/
// releases through these same functions -- see vm.c's call sites.
void retainObject(Obj* object);
void releaseObject(Obj* object);
void retainValue(Value value);
void releaseValue(Value value);
void retainTableValues(Table* table);
//< Challenge 26.3 ref-count-h
//> Garbage Collection collect-garbage-h
void collectGarbage();
//< Garbage Collection collect-garbage-h
//> Strings free-objects-h
void freeObjects();
//< Strings free-objects-h

#endif
