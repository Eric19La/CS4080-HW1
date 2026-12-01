//> Chunks of Bytecode memory-c
#include <stdlib.h>
//> Challenge 14.3 allocator-includes
#include <stdio.h>
#include <string.h>
//< Challenge 14.3 allocator-includes

//> Garbage Collection memory-include-compiler
#include "compiler.h"
//< Garbage Collection memory-include-compiler
#include "memory.h"
//> Strings memory-include-vm
#include "vm.h"
//< Strings memory-include-vm
//> Garbage Collection debug-log-includes

#ifdef DEBUG_LOG_GC
#include <stdio.h>
#include "debug.h"
#endif
//< Garbage Collection debug-log-includes
//> Garbage Collection heap-grow-factor

#define GC_HEAP_GROW_FACTOR 2
//< Garbage Collection heap-grow-factor

//> Challenge 14.3 custom-allocator
// A hand-rolled explicit-free-list allocator over a single arena
// obtained from malloc() exactly once (in initAllocator()). No other
// code in this file calls malloc()/realloc()/free() again.
//
// Every block -- free or in use -- starts with a BlockHeader and ends
// with a footer (a bare size_t, a duplicate of header->size). Storing
// the size at both ends ("boundary tags") is what makes coalescing
// possible in both directions: from any block you can step forward by
// `size` bytes to find the next block's header, or step backward by
// sizeof(size_t) bytes to read the *previous* block's footer and learn
// its size (and therefore its header's address) without needing any
// separate index of blocks.

typedef struct BlockHeader {
  size_t size;               // Total size: header + payload + footer.
  bool free;
  struct BlockHeader* next;  // Valid only while this block is free.
} BlockHeader;

#define HEADER_SIZE sizeof(BlockHeader)
#define FOOTER_SIZE sizeof(size_t)
#define BLOCK_OVERHEAD (HEADER_SIZE + FOOTER_SIZE)
#define ALLOC_ALIGNMENT 8
#define MIN_PAYLOAD ALLOC_ALIGNMENT

static char* arenaStart = NULL;
static char* arenaEnd = NULL;
static BlockHeader* freeList = NULL;

static size_t alignUp(size_t size) {
  return (size + (ALLOC_ALIGNMENT - 1)) & ~(size_t)(ALLOC_ALIGNMENT - 1);
}

static size_t* footerOf(BlockHeader* header) {
  return (size_t*)((char*)header + header->size - FOOTER_SIZE);
}

static void writeFooter(BlockHeader* header) {
  *footerOf(header) = header->size;
}

void initAllocator(size_t arenaSize) {
  arenaStart = (char*)malloc(arenaSize);
  if (arenaStart == NULL) {
    fprintf(stderr, "Fatal: could not allocate interpreter arena.\n");
    exit(1);
  }
  arenaEnd = arenaStart + arenaSize;

  BlockHeader* header = (BlockHeader*)arenaStart;
  header->size = arenaSize;
  header->free = true;
  header->next = NULL;
  writeFooter(header);

  freeList = header;
}

static void removeFromFreeList(BlockHeader* target) {
  if (freeList == target) {
    freeList = target->next;
    return;
  }

  BlockHeader* current = freeList;
  while (current != NULL && current->next != target) {
    current = current->next;
  }
  if (current != NULL) {
    current->next = target->next;
  }
}

// First-fit: walk the free list and take the first block big enough.
// Simple, not segregated-by-size the way a real allocator would be --
// fine here since getLine()-style "doesn't need to be fast" applies:
// this is a teaching VM, not a production allocator.
static void* arenaMalloc(size_t size) {
  if (size == 0) size = 1;
  size_t needed = alignUp(size) + BLOCK_OVERHEAD;

  BlockHeader* current = freeList;
  while (current != NULL && current->size < needed) {
    current = current->next;
  }

  if (current == NULL) return NULL; // Arena exhausted.

  removeFromFreeList(current);

  size_t remaining = current->size - needed;
  if (remaining >= BLOCK_OVERHEAD + MIN_PAYLOAD) {
    // Split off the unused tail into its own free block rather than
    // handing the caller more space than they asked for.
    BlockHeader* split = (BlockHeader*)((char*)current + needed);
    split->size = remaining;
    split->free = true;
    split->next = freeList;
    writeFooter(split);
    freeList = split;

    current->size = needed;
  }
  // Otherwise the leftover sliver is too small to ever be useful as
  // its own block, so just hand the whole thing over.

  current->free = false;
  writeFooter(current);
  return (char*)current + HEADER_SIZE;
}

static void arenaFree(void* pointer) {
  if (pointer == NULL) return;

  BlockHeader* header = (BlockHeader*)((char*)pointer - HEADER_SIZE);
  header->free = true;

  // Forward coalesce: is the next block (by address) free?
  char* nextAddr = (char*)header + header->size;
  if (nextAddr < arenaEnd) {
    BlockHeader* next = (BlockHeader*)nextAddr;
    if (next->free) {
      removeFromFreeList(next);
      header->size += next->size;
    }
  }

  // Backward coalesce: is the block before this one (by address) free?
  // Its footer sits immediately before our own header.
  if ((char*)header > arenaStart) {
    size_t precedingSize = *(size_t*)((char*)header - FOOTER_SIZE);
    BlockHeader* preceding = (BlockHeader*)((char*)header - precedingSize);
    if ((char*)preceding >= arenaStart && preceding->free) {
      // Absorb `header` into `preceding`, which is already linked in
      // the free list -- no list surgery needed, just grow it.
      preceding->size += header->size;
      writeFooter(preceding);
      return;
    }
  }

  writeFooter(header);
  header->next = freeList;
  freeList = header;
}

// Raw realloc()-equivalent against the arena -- no GC bookkeeping.
// Exists as a separate layer under reallocate() so that markObject()'s
// gray stack (bookkeeping memory for the collector itself, not Lox
// heap memory) can grow without affecting vm.bytesAllocated or
// re-triggering collectGarbage() while a collection is already running.
static void* arenaRealloc(void* pointer, size_t oldSize, size_t newSize) {
  if (newSize == 0) {
    arenaFree(pointer);
    return NULL;
  }

  void* result = arenaMalloc(newSize);
  if (result == NULL) return NULL;

  if (pointer != NULL) {
    size_t copySize = oldSize < newSize ? oldSize : newSize;
    memcpy(result, pointer, copySize);
    arenaFree(pointer);
  }

  return result;
}
//< Challenge 14.3 custom-allocator

void* reallocate(void* pointer, size_t oldSize, size_t newSize) {
//> Garbage Collection updated-bytes-allocated
  vm.bytesAllocated += newSize - oldSize;
//< Garbage Collection updated-bytes-allocated
//> Garbage Collection call-collect
  if (newSize > oldSize) {
#ifdef DEBUG_STRESS_GC
    collectGarbage();
#endif
//> collect-on-next

    if (vm.bytesAllocated > vm.nextGC) {
      collectGarbage();
    }
//< collect-on-next
  }

//< Garbage Collection call-collect
  if (newSize == 0) {
//> Challenge 14.3 reallocate-uses-arena-free
    arenaFree(pointer);
//< Challenge 14.3 reallocate-uses-arena-free
    return NULL;
  }

//> Challenge 14.3 reallocate-uses-arena-realloc
  void* result = arenaRealloc(pointer, oldSize, newSize);
//< Challenge 14.3 reallocate-uses-arena-realloc
//> out-of-memory
  if (result == NULL) exit(1);
//< out-of-memory
  return result;
}
//> Garbage Collection mark-object
void markObject(Obj* object) {
  if (object == NULL) return;
//> check-is-marked
  // Challenge 26.2: "already marked this cycle" is now a comparison
  // against the current epoch, not a flag read.
  if (object->markedEpoch == vm.currentEpoch) return;

//< check-is-marked
//> log-mark-object
#ifdef DEBUG_LOG_GC
  printf("%p mark ", (void*)object);
  printValue(OBJ_VAL(object));
  printf("\n");
#endif

//< log-mark-object
  object->markedEpoch = vm.currentEpoch; // Challenge 26.2
//> add-to-gray-stack

  if (vm.grayCapacity < vm.grayCount + 1) {
//> Challenge 14.3 gray-stack-uses-arena
    int oldGrayCapacity = vm.grayCapacity;
    vm.grayCapacity = GROW_CAPACITY(vm.grayCapacity);
    vm.grayStack = (Obj**)arenaRealloc(vm.grayStack,
        sizeof(Obj*) * oldGrayCapacity, sizeof(Obj*) * vm.grayCapacity);
//< Challenge 14.3 gray-stack-uses-arena
//> exit-gray-stack

    if (vm.grayStack == NULL) exit(1);
//< exit-gray-stack
  }

  vm.grayStack[vm.grayCount++] = object;
//< add-to-gray-stack
}
//< Garbage Collection mark-object
//> Garbage Collection mark-value
void markValue(Value value) {
  if (IS_OBJ(value)) markObject(AS_OBJ(value));
}
//< Garbage Collection mark-value
//> Challenge 26.3 ref-counting
// Which Obj types participate in reference counting. Deliberately
// scoped to the "wrapper/container" types a running Lox program
// actually allocates and discards in bulk -- instances, closures,
// upvalues, bound methods. OBJ_CLASS, OBJ_FUNCTION, OBJ_NATIVE, and
// OBJ_STRING are excluded on purpose:
//   - Every ObjString is already weakly interned (vm.strings +
//     tableRemoveWhite) and used as the KEY in every identifier/
//     field/method hash table in the VM. Making strings refcounted
//     too would mean also retaining/releasing every hash table KEY
//     and every chunk constant (strings and functions alike are
//     created at compile time and pushed through push()/pop() during
//     chunk-constant-table insertion) -- correctly covering THAT is a
//     much deeper, much riskier rewrite than this augment attempts.
//   - ObjClass/ObjFunction are typically long-lived, close to
//     constants for a whole program run, so eagerly freeing them
//     early buys little in practice.
// Mark-sweep remains fully authoritative for all four excluded types,
// exactly as before this challenge -- nothing below ever touches
// their refCount, which stays 0 forever.
static bool isRefCounted(ObjType type) {
  switch (type) {
    case OBJ_INSTANCE:
    case OBJ_CLOSURE:
    case OBJ_UPVALUE:
    case OBJ_BOUND_METHOD:
      return true;
    default:
      return false;
  }
}

static void eagerFreeObject(Obj* object);
static void freeObject(Obj* object); // defined further down, used above too

void retainObject(Obj* object) {
  if (object == NULL || !isRefCounted(object->type)) return;
  object->refCount++;
}

void releaseObject(Obj* object) {
  if (object == NULL || !isRefCounted(object->type)) return;
  object->refCount--;
  if (object->refCount <= 0) {
    eagerFreeObject(object);
  }
}

void retainValue(Value value) {
  if (IS_OBJ(value)) retainObject(AS_OBJ(value));
}

void releaseValue(Value value) {
  if (IS_OBJ(value)) releaseObject(AS_OBJ(value));
}

static void releaseTableValues(Table* table) {
  for (int i = 0; i < table->capacity; i++) {
    Entry* entry = &table->entries[i];
    if (entry->state == ENTRY_OCCUPIED) releaseValue(entry->value);
  }
}

// Used by OP_INHERIT: tableAddAll() copies every entry straight from
// the superclass's method table into the (guaranteed-empty, since
// OP_INHERIT always runs before any OP_METHOD) subclass table --
// every one of those copied values is now a NEW persistent reference
// that needs its own retain.
void retainTableValues(Table* table) {
  for (int i = 0; i < table->capacity; i++) {
    Entry* entry = &table->entries[i];
    if (entry->state == ENTRY_OCCUPIED) retainValue(entry->value);
  }
}

// Decrements the refcount of every reference-counted Obj that
// `object` itself directly holds -- the release-side mirror of
// blackenObject(), but for reclamation instead of marking. Called
// ONLY from eagerFreeObject() below, NEVER from sweep(): sweep's own
// root-reachability pass is a complete, independent mechanism (the
// cycle backstop), and letting IT also cascade-release could unlink/
// free an object sweep's traversal hasn't reached yet, corrupting
// that traversal mid-walk. Keeping the two destruction paths fully
// separate avoids that hazard entirely -- sweep() never calls this.
static void releaseChildren(Obj* object) {
  switch (object->type) {
    case OBJ_BOUND_METHOD: {
      ObjBoundMethod* bound = (ObjBoundMethod*)object;
      releaseValue(bound->receiver);
      releaseValue(bound->method);
      break;
    }
    case OBJ_CLOSURE: {
      ObjClosure* closure = (ObjClosure*)object;
      for (int i = 0; i < closure->upvalueCount; i++) {
        releaseObject((Obj*)closure->upvalues[i]);
      }
      // closure->function is OBJ_FUNCTION -- not refcounted, nothing
      // to release.
      break;
    }
    case OBJ_INSTANCE: {
      ObjInstance* instance = (ObjInstance*)object;
      releaseTableValues(&instance->fields);
      break;
    }
    case OBJ_UPVALUE: {
      ObjUpvalue* upvalue = (ObjUpvalue*)object;
      // Only release `closed` if this upvalue actually IS closed
      // (location points at its own closed field) -- while open,
      // `closed` just holds a stale NIL_VAL from newUpvalue(), and
      // the real value lives on the stack, handled independently by
      // whatever stack operation eventually discards that slot.
      if (upvalue->location == &upvalue->closed) {
        releaseValue(upvalue->closed);
      }
      break;
    }
    default:
      break; // Not refcounted, or holds no refcounted children.
  }
}

static void unlinkObject(Obj* object) {
  if (object->prev != NULL) object->prev->next = object->next;
  else vm.objects = object->next;
  if (object->next != NULL) object->next->prev = object->prev;
}

// An OPEN upvalue is unconditionally scanned as its own GC root by
// markRoots() (see the vm.openUpvalues loop there) -- sweep() can
// therefore never free one while it's open, and today, nothing else
// does either (only closeUpvalues() ever removes one from this list).
// Eager refcount-triggered frees are the first thing that CAN free an
// open upvalue early, so this list also needs fixing up, or
// markRoots() would walk straight into freed memory next cycle.
// vm.openUpvalues is singly linked and typically short (bounded by
// how many enclosing calls are currently mid-execution with a
// captured local), so an O(n) scan-and-unlink here is fine.
static void unlinkOpenUpvalue(ObjUpvalue* upvalue) {
  if (vm.openUpvalues == upvalue) {
    vm.openUpvalues = upvalue->next;
    return;
  }
  ObjUpvalue* prev = vm.openUpvalues;
  while (prev != NULL && prev->next != upvalue) {
    prev = prev->next;
  }
  if (prev != NULL) prev->next = upvalue->next;
}

static void eagerFreeObject(Obj* object) {
#ifdef DEBUG_LOG_GC
  printf("%p refcount-free ", (void*)object);
  printValue(OBJ_VAL(object));
  printf("\n");
#endif
  if (object->type == OBJ_UPVALUE) {
    ObjUpvalue* upvalue = (ObjUpvalue*)object;
    if (upvalue->location != &upvalue->closed) {
      unlinkOpenUpvalue(upvalue);
    }
  }
  releaseChildren(object);
  unlinkObject(object);
  freeObject(object);
}
//< Challenge 26.3 ref-counting
//> Garbage Collection mark-array
static void markArray(ValueArray* array) {
  for (int i = 0; i < array->count; i++) {
    markValue(array->values[i]);
  }
}
//< Garbage Collection mark-array
//> Garbage Collection blacken-object
static void blackenObject(Obj* object) {
//> log-blacken-object
#ifdef DEBUG_LOG_GC
  printf("%p blacken ", (void*)object);
  printValue(OBJ_VAL(object));
  printf("\n");
#endif

//< log-blacken-object
  switch (object->type) {
//> Methods and Initializers blacken-bound-method
    case OBJ_BOUND_METHOD: {
      ObjBoundMethod* bound = (ObjBoundMethod*)object;
      markValue(bound->receiver);
      markValue(bound->method); // Challenge 25.1: method is now a Value
      break;
    }
//< Methods and Initializers blacken-bound-method
//> Classes and Instances blacken-class
    case OBJ_CLASS: {
      ObjClass* klass = (ObjClass*)object;
      markObject((Obj*)klass->name);
//> Methods and Initializers mark-methods
      markTable(&klass->methods);
//< Methods and Initializers mark-methods
      break;
    }
//< Classes and Instances blacken-class
//> blacken-closure
    case OBJ_CLOSURE: {
      ObjClosure* closure = (ObjClosure*)object;
      markObject((Obj*)closure->function);
      for (int i = 0; i < closure->upvalueCount; i++) {
        markObject((Obj*)closure->upvalues[i]);
      }
      break;
    }
//< blacken-closure
//> blacken-function
    case OBJ_FUNCTION: {
      ObjFunction* function = (ObjFunction*)object;
      markObject((Obj*)function->name);
      markArray(&function->chunk.constants);
      break;
    }
//< blacken-function
//> Classes and Instances blacken-instance
    case OBJ_INSTANCE: {
      ObjInstance* instance = (ObjInstance*)object;
      markObject((Obj*)instance->klass);
      markTable(&instance->fields);
      break;
    }
//< Classes and Instances blacken-instance
//> blacken-upvalue
    case OBJ_UPVALUE:
      markValue(((ObjUpvalue*)object)->closed);
      break;
//< blacken-upvalue
    case OBJ_NATIVE:
    case OBJ_STRING:
      break;
  }
}
//< Garbage Collection blacken-object
//> Strings free-object
static void freeObject(Obj* object) {
//> Garbage Collection log-free-object
#ifdef DEBUG_LOG_GC
  printf("%p free type %d\n", (void*)object, object->type);
#endif

//< Garbage Collection log-free-object
  switch (object->type) {
//> Methods and Initializers free-bound-method
    case OBJ_BOUND_METHOD:
      FREE(ObjBoundMethod, object);
      break;
//< Methods and Initializers free-bound-method
//> Classes and Instances free-class
    case OBJ_CLASS: {
//> Methods and Initializers free-methods
      ObjClass* klass = (ObjClass*)object;
      freeTable(&klass->methods);
//< Methods and Initializers free-methods
      FREE(ObjClass, object);
      break;
    } // [braces]
//< Classes and Instances free-class
//> Closures free-closure
    case OBJ_CLOSURE: {
//> free-upvalues
      ObjClosure* closure = (ObjClosure*)object;
      FREE_ARRAY(ObjUpvalue*, closure->upvalues,
                 closure->upvalueCount);
//< free-upvalues
      FREE(ObjClosure, object);
      break;
    }
//< Closures free-closure
//> Calls and Functions free-function
    case OBJ_FUNCTION: {
      ObjFunction* function = (ObjFunction*)object;
      freeChunk(&function->chunk);
      FREE(ObjFunction, object);
      break;
    }
//< Calls and Functions free-function
//> Classes and Instances free-instance
    case OBJ_INSTANCE: {
      ObjInstance* instance = (ObjInstance*)object;
      freeTable(&instance->fields);
      FREE(ObjInstance, object);
      break;
    }
//< Classes and Instances free-instance
//> Calls and Functions free-native
    case OBJ_NATIVE:
      FREE(ObjNative, object);
      break;
//< Calls and Functions free-native
//> Challenge 19.1 free-string-flex
    case OBJ_STRING: {
      // The chars are now part of THIS SAME allocation (flexible
      // array member), not a separate one -- one free, sized to
      // match exactly what allocateString() originally requested.
      ObjString* string = (ObjString*)object;
      reallocate(string, sizeof(ObjString) + string->length + 1, 0);
      break;
    }
//< Challenge 19.1 free-string-flex
//> Closures free-upvalue
    case OBJ_UPVALUE:
      FREE(ObjUpvalue, object);
      break;
//< Closures free-upvalue
  }
}
//< Strings free-object
//> Garbage Collection mark-roots
static void markRoots() {
  for (Value* slot = vm.stack; slot < vm.stackTop; slot++) {
    markValue(*slot);
  }
//> mark-closures

  for (int i = 0; i < vm.frameCount; i++) {
    // Challenge 25.1: closure is NULL for a bare-function frame, but
    // function is always set -- mark both explicitly rather than
    // relying on the callee also still sitting in frame->slots[0] on
    // the value stack (true today, but not a guarantee worth leaning
    // on silently).
    markObject((Obj*)vm.frames[i].function);
    markObject((Obj*)vm.frames[i].closure);
  }
//< mark-closures
//> mark-open-upvalues

  for (ObjUpvalue* upvalue = vm.openUpvalues;
       upvalue != NULL;
       upvalue = upvalue->next) {
    markObject((Obj*)upvalue);
  }
//< mark-open-upvalues
//> mark-globals
//> Challenge 21.2 mark-globals-array

  for (int i = 0; i < vm.globalCount; i++) {
    markValue(vm.globals[i].value);
    markObject((Obj*)vm.globals[i].name);
  }
  markTable(&vm.globalNames);
//< Challenge 21.2 mark-globals-array
//< mark-globals
//> call-mark-compiler-roots
  markCompilerRoots();
//< call-mark-compiler-roots
//> Methods and Initializers mark-init-string
  markObject((Obj*)vm.initString);
//< Methods and Initializers mark-init-string
}
//< Garbage Collection mark-roots
//> Garbage Collection trace-references
static void traceReferences() {
  while (vm.grayCount > 0) {
    Obj* object = vm.grayStack[--vm.grayCount];
    blackenObject(object);
  }
}
//< Garbage Collection trace-references
//> Garbage Collection sweep
static void sweep() {
  // Challenge 26.3: now that Obj is doubly linked (for the eager
  // refcount-free path's O(1) unlink), a survivor needs no special
  // handling here at all -- just advance. An unreached object is
  // unlinked and freed exactly as before; unlinkObject() replaces the
  // old manual "remember the previous node" bookkeeping. Deliberately
  // does NOT cascade-release what the freed object was pointing at
  // (see releaseChildren()'s comment) -- this is mark-sweep's own
  // independent reachability-based free, the cycle backstop, and
  // stays that way regardless of refcounting.
  Obj* object = vm.objects;
  while (object != NULL) {
    Obj* next = object->next;
    // Challenge 26.2: a survivor's markedEpoch already equals
    // vm.currentEpoch from markObject() having just stamped it during
    // this same cycle's trace -- nothing needs resetting here. It'll
    // automatically read as "unmarked" again next cycle the instant
    // collectGarbage() bumps vm.currentEpoch, without touching this
    // object (or any other survivor) at all.
    if (object->markedEpoch != vm.currentEpoch) {
      unlinkObject(object);
      freeObject(object);
    }
    object = next;
  }
}
//< Garbage Collection sweep
//> Garbage Collection collect-garbage
void collectGarbage() {
//> log-before-collect
#ifdef DEBUG_LOG_GC
  printf("-- gc begin\n");
//> log-before-size
  size_t before = vm.bytesAllocated;
//< log-before-size
#endif
//< log-before-collect
//> Challenge 26.2 bump-epoch
  // Every object's existing markedEpoch stamp (from the LAST cycle)
  // is now automatically stale -- this one line is the entire
  // "unmark everything" step, replacing an O(live-objects) write pass.
  vm.currentEpoch++;
//< Challenge 26.2 bump-epoch
//> call-mark-roots

  markRoots();
//< call-mark-roots
//> call-trace-references
  traceReferences();
//< call-trace-references
//> sweep-strings
  tableRemoveWhite(&vm.strings);
//< sweep-strings
//> call-sweep
  sweep();
//< call-sweep
//> update-next-gc

  vm.nextGC = vm.bytesAllocated * GC_HEAP_GROW_FACTOR;
//< update-next-gc
//> log-after-collect

#ifdef DEBUG_LOG_GC
  printf("-- gc end\n");
//> log-collected-amount
  printf("   collected %zu bytes (from %zu to %zu) next at %zu\n",
         before - vm.bytesAllocated, before, vm.bytesAllocated,
         vm.nextGC);
//< log-collected-amount
#endif
//< log-after-collect
}
//< Garbage Collection collect-garbage
//> Strings free-objects
void freeObjects() {
  Obj* object = vm.objects;
  while (object != NULL) {
    Obj* next = object->next;
    freeObject(object);
    object = next;
  }
//> Garbage Collection free-gray-stack

//> Challenge 14.3 free-gray-stack-uses-arena
  arenaFree(vm.grayStack);
//< Challenge 14.3 free-gray-stack-uses-arena
//< Garbage Collection free-gray-stack
}
//< Strings free-objects
