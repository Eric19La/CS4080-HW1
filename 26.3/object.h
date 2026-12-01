//> Strings object-h
#ifndef clox_object_h
#define clox_object_h

#include "common.h"
//> Calls and Functions object-include-chunk
#include "chunk.h"
//< Calls and Functions object-include-chunk
//> Classes and Instances object-include-table
#include "table.h"
//< Classes and Instances object-include-table
#include "value.h"
//> obj-type-macro

#define OBJ_TYPE(value)        (AS_OBJ(value)->type)
//< obj-type-macro
//> is-string

//> Methods and Initializers is-bound-method
#define IS_BOUND_METHOD(value) isObjType(value, OBJ_BOUND_METHOD)
//< Methods and Initializers is-bound-method
//> Classes and Instances is-class
#define IS_CLASS(value)        isObjType(value, OBJ_CLASS)
//< Classes and Instances is-class
//> Closures is-closure
#define IS_CLOSURE(value)      isObjType(value, OBJ_CLOSURE)
//< Closures is-closure
//> Calls and Functions is-function
#define IS_FUNCTION(value)     isObjType(value, OBJ_FUNCTION)
//< Calls and Functions is-function
//> Classes and Instances is-instance
#define IS_INSTANCE(value)     isObjType(value, OBJ_INSTANCE)
//< Classes and Instances is-instance
//> Calls and Functions is-native
#define IS_NATIVE(value)       isObjType(value, OBJ_NATIVE)
//< Calls and Functions is-native
#define IS_STRING(value)       isObjType(value, OBJ_STRING)
//< is-string
//> as-string

//> Methods and Initializers as-bound-method
#define AS_BOUND_METHOD(value) ((ObjBoundMethod*)AS_OBJ(value))
// Challenge 25.1: a bound method's underlying method is now a bare
// Value (holding either an ObjClosure or ObjFunction) instead of
// always an ObjClosure*, matching the same "only wrap when it needs
// upvalues" treatment given to plain function declarations.
//< Methods and Initializers as-bound-method
//> Classes and Instances as-class
#define AS_CLASS(value)        ((ObjClass*)AS_OBJ(value))
//< Classes and Instances as-class
//> Closures as-closure
#define AS_CLOSURE(value)      ((ObjClosure*)AS_OBJ(value))
//< Closures as-closure
//> Calls and Functions as-function
#define AS_FUNCTION(value)     ((ObjFunction*)AS_OBJ(value))
//< Calls and Functions as-function
//> Classes and Instances as-instance
#define AS_INSTANCE(value)     ((ObjInstance*)AS_OBJ(value))
//< Classes and Instances as-instance
//> Calls and Functions as-native
#define AS_NATIVE(value) \
    (((ObjNative*)AS_OBJ(value))->function)
//< Calls and Functions as-native
#define AS_STRING(value)       ((ObjString*)AS_OBJ(value))
#define AS_CSTRING(value)      (((ObjString*)AS_OBJ(value))->chars)
//< as-string
//> obj-type

typedef enum {
//> Methods and Initializers obj-type-bound-method
  OBJ_BOUND_METHOD,
//< Methods and Initializers obj-type-bound-method
//> Classes and Instances obj-type-class
  OBJ_CLASS,
//< Classes and Instances obj-type-class
//> Closures obj-type-closure
  OBJ_CLOSURE,
//< Closures obj-type-closure
//> Calls and Functions obj-type-function
  OBJ_FUNCTION,
//< Calls and Functions obj-type-function
//> Classes and Instances obj-type-instance
  OBJ_INSTANCE,
//< Classes and Instances obj-type-instance
//> Calls and Functions obj-type-native
  OBJ_NATIVE,
//< Calls and Functions obj-type-native
  OBJ_STRING,
//> Closures obj-type-upvalue
  OBJ_UPVALUE
//< Closures obj-type-upvalue
} ObjType;
//< obj-type

struct Obj {
  ObjType type;
//> Challenge 26.2 mark-epoch-field
  // Replaces a plain `bool isMarked` that sweep() had to explicitly
  // write `false` into on every single surviving object, every single
  // collection, just to reset it for the next cycle. Instead, this
  // stores WHICH collection cycle last proved the object reachable.
  // "Marked this cycle" becomes `markedEpoch == vm.currentEpoch`
  // (checked, never written, by anything that only wants to read the
  // mark state) instead of a flag that has to be actively cleared --
  // bumping vm.currentEpoch once per collectGarbage() call makes every
  // object's *old* stamp implicitly stale, with zero writes to any of
  // them. A full retracing from the roots every cycle (unchanged from
  // plain mark-sweep) re-stamps whatever's still actually reachable
  // with the new epoch as a side effect of marking it.
  int markedEpoch;
//< Challenge 26.2 mark-epoch-field
//> Challenge 26.3 ref-count-field
  // How many reference-counted storage locations (stack slots,
  // globals, locals, upvalues, instance fields -- see memory.c's
  // isRefCounted()) currently hold a pointer to this object. Only
  // meaningful for the object types memory.c's isRefCounted()
  // returns true for; 0 for every other type, forever, since nothing
  // ever increments/decrements it for those. Reaching 0 triggers an
  // IMMEDIATE free, independent of (and ahead of) whatever mark-sweep
  // cycle would eventually have reclaimed it -- mark-sweep remains
  // the backstop for reference cycles, which refcounting alone can
  // never collect (a cycle's members keep each other above 0 forever).
  int refCount;
//< Challenge 26.3 ref-count-field
//> next-field
  struct Obj* next;
//< next-field
//> Challenge 26.3 prev-field
  // Makes vm.objects doubly linked so an eager, refcount-triggered
  // free can unlink itself in O(1) from wherever it is in the list,
  // without sweep()'s singly-linked "remember the previous node as
  // you walk" trick (which only works for removal during a single
  // full forward traversal, not an unlink from an arbitrary point).
  struct Obj* prev;
//< Challenge 26.3 prev-field
};
//> Calls and Functions obj-function

typedef struct {
  Obj obj;
  int arity;
//> Closures upvalue-count
  int upvalueCount;
//< Closures upvalue-count
  Chunk chunk;
  ObjString* name;
} ObjFunction;
//< Calls and Functions obj-function
//> Calls and Functions obj-native

//> Challenge 24.3 native-fn-signals-error
// Returns true on success, with the real return value written through
// `result`. Returns false to signal a runtime error -- the native is
// responsible for calling runtimeError() itself (it's defined in the
// same file, vm.c, as every native function in this VM) before
// returning false; callValue() just propagates the failure.
typedef bool (*NativeFn)(int argCount, Value* args, Value* result);
//< Challenge 24.3 native-fn-signals-error

typedef struct {
  Obj obj;
  NativeFn function;
//> Challenge 24.2 native-arity-field
  int arity;
//< Challenge 24.2 native-arity-field
} ObjNative;
//< Calls and Functions obj-native
//> obj-string

struct ObjString {
  Obj obj;
  int length;
//> Hash Tables obj-string-hash
  uint32_t hash;
//< Hash Tables obj-string-hash
//> Challenge 19.1 flexible-array-member
  // Flexible array member: the character data lives in the SAME heap
  // allocation as this struct, right after it, instead of a separate
  // char* to a second allocation. Must be declared last.
  char chars[];
//< Challenge 19.1 flexible-array-member
};
//< obj-string
//> Closures obj-upvalue
typedef struct ObjUpvalue {
  Obj obj;
  Value* location;
//> closed-field
  Value closed;
//< closed-field
//> next-field
  struct ObjUpvalue* next;
//< next-field
} ObjUpvalue;
//< Closures obj-upvalue
//> Closures obj-closure
typedef struct {
  Obj obj;
  ObjFunction* function;
//> upvalue-fields
  ObjUpvalue** upvalues;
  int upvalueCount;
//< upvalue-fields
} ObjClosure;
//< Closures obj-closure
//> Classes and Instances obj-class

typedef struct {
  Obj obj;
  ObjString* name;
//> Methods and Initializers class-methods
  Table methods;
//< Methods and Initializers class-methods
} ObjClass;
//< Classes and Instances obj-class
//> Classes and Instances obj-instance

typedef struct {
  Obj obj;
  ObjClass* klass;
  Table fields; // [fields]
} ObjInstance;
//< Classes and Instances obj-instance

//> Methods and Initializers obj-bound-method
typedef struct {
  Obj obj;
  Value receiver;
  Value method; // Challenge 25.1: ObjClosure* or ObjFunction*, wrapped
} ObjBoundMethod;

//< Methods and Initializers obj-bound-method
//> Methods and Initializers new-bound-method-h
ObjBoundMethod* newBoundMethod(Value receiver,
                               Value method); // Challenge 25.1
//< Methods and Initializers new-bound-method-h
//> Classes and Instances new-class-h
ObjClass* newClass(ObjString* name);
//< Classes and Instances new-class-h
//> Closures new-closure-h
ObjClosure* newClosure(ObjFunction* function);
//< Closures new-closure-h
//> Calls and Functions new-function-h
ObjFunction* newFunction();
//< Calls and Functions new-function-h
//> Classes and Instances new-instance-h
ObjInstance* newInstance(ObjClass* klass);
//< Classes and Instances new-instance-h
//> Calls and Functions new-native-h
ObjNative* newNative(NativeFn function, int arity); // Challenge 24.2
//< Calls and Functions new-native-h
//> take-string-h
ObjString* takeString(char* chars, int length);
//< take-string-h
//> copy-string-h
ObjString* copyString(const char* chars, int length);
//> Closures new-upvalue-h
ObjUpvalue* newUpvalue(Value* slot);
//< Closures new-upvalue-h
//> print-object-h
void printObject(Value value);
//< print-object-h

//< copy-string-h
//> is-obj-type
static inline bool isObjType(Value value, ObjType type) {
  return IS_OBJ(value) && AS_OBJ(value)->type == type;
}

//< is-obj-type
#endif
