/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef __PH7INT_H__
#define __PH7INT_H__
/* Internal interface definitions for PH7. */
#define PH7_PRIVATE
#include "ph7.h"

/* Return a human-readable PHP type name for a memory object value. */
PH7_PRIVATE const char *ph7_type_name(ph7_value *pVal);

/* Granular SX library includes */
#include "sxtypes.h"      /* Base types: sxi32, sxu32, sxptr, sxreal, etc. */
#include "sxmacros.h"     /* SyString macros, linked list macros, byte operations */
#include "sxset.h"        /* SySet and SyBlob structures */
#include "sxmem.h"        /* SyMemBackend, SyMemBlock, SyMemHeader */
#include "sxmutex.h"      /* Mutex types and macros */
#include "sxhash.h"       /* Hash functions: SyBinHash, SyStrHash */
#include "sxhashtable.h"  /* SyHash, SyHashEntry structures */
#include "sxrand.h"       /* SyPRNGCtx structure */
#include "sxlex.h"        /* SyLex, SyToken, SyStream structures */
#include "sxfmt.h"        /* Formatting functions */
#include "sxstr.h"        /* String functions */
#include "sxutils.h"      /* Numeric parsing functions */
#include "sxbase64.h"     /* Base64 encode/decode */
#include "sxuri.h"        /* URI encode/decode */
#include "sxtime.h"       /* Time utilities */
#include "sxdigest.h"     /* MD5Context, SHA1Context, digest functions */
#include "sxblowfish.h"   /* bcrypt (Blowfish) password hashing */
#include "sxcrypt.h"      /* Unix crypt(3): DES/MD5/SHA-crypt behind crypt() */
#include "sxargon2.h"     /* Argon2i/id (RFC 9106) behind password_hash() */

#ifndef PH7_PI
/* Value of PI */
/* pi to DOUBLE precision. It used to be 3.1415926535898 -- only 14 significant
 * digits -- so M_PI differed from php's in the 13th place and every trig result
 * built on it was quietly off (rad2deg(M_PI) gave 180.0000000000004). */
#define PH7_PI 3.14159265358979323846
#endif
/* Uncaught/in-flight exception code value. A foreign function (built-in) that
 * propagates a callback-raised exception returns this so the OP_CALL dispatcher
 * unwinds through the nearest try/catch. */
#define PH7_EXCEPTION -255
/*
 * Constants for the largest and smallest possible 64-bit signed integers.
 * These macros are designed to work correctly on both 32-bit and 64-bit
 * compilers.
 */
#ifndef LARGEST_INT64
#define LARGEST_INT64  (0xffffffff|(((sxi64)0x7fffffff)<<32))
#endif
#ifndef SMALLEST_INT64
#define SMALLEST_INT64 (((sxi64)-1) - LARGEST_INT64)
#endif
/* Maximum input size for ph7_compile() in bytes. Override at build time with
 * -DPH7_MAX_INPUT_SIZE=N (e.g. a smaller value for embedded/tiny targets).
 * Runtime override: ph7_config(engine, PH7_CONFIG_MAX_INPUT, n). */
#ifndef PH7_MAX_INPUT_SIZE
#define PH7_MAX_INPUT_SIZE (64u*1024u*1024u)
#endif
/* Forward declaration of private structures */
typedef struct ph7_class_instance ph7_class_instance;
typedef struct ph7_foreach_info   ph7_foreach_info;
typedef struct ph7_foreach_step   ph7_foreach_step;
typedef struct ph7_hashmap_node   ph7_hashmap_node;
typedef struct ph7_hashmap        ph7_hashmap;
typedef struct ph7_class          ph7_class;
typedef struct PH7_NativeIterVtab PH7_NativeIterVtab;


/* PH7 private declaration */
/*
 * Memory Objects.
 * Internally, the PH7 virtual machine manipulates nearly all PHP values
 * [i.e: string, int, float, resource, object, bool, null] as ph7_values structures.
 * Each ph7_values struct may cache multiple representations (string, integer etc.)
 * of the same value.
 */
struct ph7_value
{
	ph7_real rVal;      /* Real value */
	union{
		sxi64 iVal;     /* Integer value */
		void *pOther;   /* Other values (Object, Array, Resource, Namespace, etc.) */
	}x;
	/* iFlags and nIdx are adjacent on purpose: each is four bytes and each used to
	 * sit alone in front of a pointer, so the struct carried eight bytes of padding
	 * it did nothing with. This is the engine's per-VALUE size -- every variable,
	 * every array element and every operand-stack cell is one -- so those eight
	 * bytes were 11% of it. Order only; no field changed meaning. */
	sxi32 iFlags;       /* Control flags (see below) */
	sxu32 nIdx;         /* Index number of this entry in the global object allocator */
	ph7_vm *pVm;        /* Virtual machine that own this instance */
	SyBlob sBlob;       /* String values */
};
/*
 * Copy the SCALAR half of a value -- rVal, x and iFlags, the three leading fields --
 * leaving nIdx, pVm and sBlob as the destination already had them. That is what every
 * value copy in the engine starts with (PH7_MemObjLoad and PH7_MemObjStore both do it,
 * and between them they run on nearly every instruction).
 *
 * Written out field by field rather than as one SyMemcpy of `sizeof(ph7_value) -
 * (sizeof(ph7_vm*) + sizeof(SyBlob) + sizeof(sxu32))`, which is what it used to be. That
 * spelling was exact -- the three fields ARE the first twenty bytes -- but it went out
 * of line into SyMemcpy and from there into the C library's `memcpy`, whose
 * AVX-with-ERMS entry sequence costs far more than the twenty bytes it moves: a phpcs
 * profile put `__memcpy_avx_unaligned_erms` at 6.7% of the run with two thirds of it
 * arriving from these two callers. Three assignments compile to three loads and three
 * stores with no call at all, and they say what is copied instead of computing it from
 * the size of what is not.
 */
#define PH7_MEMOBJ_COPY_SCALAR(pDst,pSrc) \
	do{ (pDst)->rVal = (pSrc)->rVal; (pDst)->x = (pSrc)->x; (pDst)->iFlags = (pSrc)->iFlags; }while(0)
/*
 * What one PH7_OP_CALL site last learned about its own callee.
 *
 * Resolving a call's NAME is the single most expensive thing the dispatch loop does:
 * php's order is the user function table first and the host table second, and a call
 * written inside a namespace is spelled QUALIFIED by the compiler, so an ordinary
 * `count($a)` in a namespaced file asks four case-insensitive hash questions --
 * `Ns\count` and `count` of hFunction, then the same pair of hHostFunction -- before
 * anything runs. Measured on the ecosystem gate's phpcs step that was 9.2% of the whole
 * run, and it is the same four answers every time the site executes.
 *
 * So each site remembers them. The record is keyed by the callee name it answers for
 * (the interned copy in ph7_vm::hCallName, compared byte for byte -- NOT by the name's
 * ADDRESS, which a freed and reused heap block could repeat) and stamped with the
 * pVm->nCallableGen it was resolved at, so declaring anything retires every site at
 * once, and a stale pEntry is never even read. A site whose callee is a VARIABLE would
 * thrash this, so the name is recorded ONCE: a site that later asks about a different
 * name is marked dead and resolves the long way for ever after.
 *
 * What is cached is the table ENTRY, never the ph7_vm_func behind it: installing an
 * overload re-points an existing entry's pUserData without touching the entry, and
 * without bumping the generation.
 */
typedef struct VmCallSite VmCallSite;
struct VmCallSite
{
	/* One record per BYTECODE SITE that has resolved a name and may resolve it again.
	 * PH7_OP_CALL owns most of them (see VmCallSiteFor); PH7_OP_LOADC owns the rest
	 * (PH7_VmConstSiteAnswer), and uses only pEntry, nGen and nNextFree -- a LOADC's
	 * name is fixed by its instruction, so there is nothing for zName to guard. One
	 * set means one free list and one release sweep for both. */
	const char *zName;   /* the callee name this record answers for (interned in hCallName,
	                      * which owns it -- a record never frees it); 0 for a LOADC site */
	SyHashEntry *pEntry; /* the entry it resolved to */
	sxu32 nName;         /* zName length */
	sxu32 nGen;          /* pVm->nCallableGen it was resolved at (0 = not resolved yet) */
	sxu32 nNextFree;     /* free-list link (index + 1) while this record is unclaimed */
	sxu8 bHost;          /* 1 = pEntry is in hHostFunction, 0 = in hFunction */
	sxu8 bEngine;        /* the bEngineCallee the answer was resolved under */
	sxu8 bDead;          /* 1 = this site has seen more than one name; never cache it */
};
/* One declaration a compile in flight has installed (ph7_vm::aUnitDecl). php compiles a
 * unit whole before it binds anything, so an eval() or include that fails to PARSE
 * declares none of the functions, classes, interfaces or traits written in it -- where
 * PHL hoists each one as its declaration compiles, and the ones above the error stayed
 * callable (and made the next correct declaration of the name a redeclaration fatal). */
typedef struct VmUnitDecl VmUnitDecl;
struct VmUnitDecl
{
	void *pDecl;   /* the ph7_vm_func or ph7_class installed */
	SyString sName;/* the name it was installed under */
	sxu8 bClass;   /* 1 = pDecl is a ph7_class in hClass, 0 = a ph7_vm_func in hFunction */
};
/* The pending offset of a `$s[k] ??= v`, owned by its MEMOBJ_AUX_COALSTROFF peek result.
 * Carries its own allocator so PH7_MemObjRelease can free it without a VM pointer, exactly
 * like VmDeferredPath. */
typedef struct VmCoalStrOff VmCoalStrOff;
struct VmCoalStrOff
{
	SyMemBackend *pAlloc;
	ph7_value sKey;      /* the RAW offset, unresolved: the store re-resolves it LOUDLY */
};
/* The pending __call / __callStatic routing, owned by its MEMOBJ_AUX_MAGICCALL carrier
 * slot. Carries its own allocator so PH7_MemObjRelease can free it without a VM pointer,
 * exactly like VmCoalStrOff.
 *
 * It used to be three fields on the VM, set by OP_MEMBER and read by the OP_CALL that
 * followed. That only held while the arguments were evaluated BEFORE the member op; once
 * the callee is resolved first — php's order — an argument that is itself a routed call
 * (`$o->outer($o->inner(1))`) runs in between and would overwrite the outer routing. The
 * record rides the slot instead, so it nests, and an abandoned call cannot leak the
 * receiver reference. */
typedef struct VmMagicCall VmMagicCall;
struct VmMagicCall
{
	SyMemBackend *pAlloc;
	ph7_class_instance *pRecv; /* OWNED receiver reference; 0 for a static routing */
	ph7_class *pClass;         /* the class whose handler answers */
	ph7_class *pLsb;           /* `static::` inside __callStatic when the call FORWARDED it
	                            * (self::/parent::/static::); 0 means pClass */
	SyBlob sName;              /* the method name as the CALL SITE spelled it */
	int bHookStore;            /* a `parent::$x::get()`/`set()` whose parent has no such
	                            * hook: the call is a read or write of the store, not a
	                            * __call routing (sName is the hook method's name) */
};
/*
 * D1 commit 2: a captured lvalue path for a deferred by-ref/by-value call argument
 * ($a["k"], $o->p, and nested/undefined-base forms). Built on a lookup MISS by the
 * LOAD_IDX/MEMBER record modes and re-walked by VmResolveDeferredArgs at OP_CALL once the
 * callee's by-ref shape is known. Owned by a MEMOBJ_AUX_DEFPATH stack slot's x.pOther.
 */
typedef struct VmDeferStep VmDeferStep;
typedef struct VmDeferredPath VmDeferredPath;
struct VmDeferStep {
	int       isProp;    /* 0 = subscript element, 1 = object property */
	int       bAppend;   /* element step with NO key: `f($a[])`, php's append. Only a by-REF
	                      * parameter may take one — a by-value binding is php's runtime
	                      * `Cannot use [] for reading` Error. */
	ph7_value sKey;      /* element: deep-copied index value (copied before pIdx is released) */
	SyString  sProp;     /* property: name, into pName below (owned by the path allocation) */
	char     *zProp;     /* property: owned copy of the name bytes (freed with the path) */
};
struct VmDeferredPath {
	SyMemBackend *pAlloc;    /* allocator, so PH7_MemObjRelease can self-free without a pVm */
	int           eRoot;     /* 0 = real container nIdx, 1 = undefined-var name, 2 = string base,
	                          * 3 = a value ALREADY FETCHED (VM_DEFER_ROOT_PREFETCH below) */
	sxu32         nRootIdx;  /* eRoot==0: aMemObj slot of the root container ($a/$o) */
	SyString      sRootName; /* eRoot==1: variable name (VM-lifetime bytecode string, borrowed) */
	sxu8          nOverKind; /* eRoot==3: which verdict a by-REFERENCE binding gets (VM_OVER_*) */
	ph7_class    *pOverClass;/* eRoot==3: the class that answered — php's message names it */
	SyString      sOverName; /* eRoot==3: the PROPERTY name (empty for an element) */
	char         *zOverName; /* eRoot==3: owned bytes behind sOverName */
	ph7_value     sPrefetch; /* eRoot==3: what the accessor answered */
	sxu32         nStep;     /* number of captured steps (outer-to-inner) */
	sxu32         nAlloc;    /* capacity of aStep */
	VmDeferStep  *aStep;     /* captured steps */
};
/*
 * eRoot == 3. Some fetches cannot be DEFERRED at all: a userland `offsetGet` (or a
 * subclass override of a native one) is a method call, and php runs it where the
 * subscript is WRITTEN, whatever the parameter turns out to be. So the accessor runs
 * at the fetch and the carrier holds its RESULT — the by-ref decision still arrives at
 * OP_CALL, and all it decides is php's `Indirect modification of overloaded element`
 * notice, since a value the container copied has no slot to alias either way.
 */
#define VM_DEFER_ROOT_PREFETCH 3
/* What a by-REFERENCE binding of a prefetched value is, in php's words. All three are
 * decided at the CALL because none of them is about the fetch: the same fetch feeding a
 * by-VALUE parameter is silent. */
#define VM_OVER_ELEM 0 /* Notice: Indirect modification of overloaded element of C has no effect */
#define VM_OVER_PROP 1 /* Notice: Indirect modification of overloaded property C::$p has no effect */
#define VM_OVER_HOOK 2 /* Error:  Indirect modification of C::$p is not allowed */
/* Allowed value types.
 */
#define MEMOBJ_STRING    0x001  /* Memory value is a UTF-8 string */
#define MEMOBJ_INT       0x002  /* Memory value is an integer */
#define MEMOBJ_REAL      0x004  /* Memory value is a real number */
#define MEMOBJ_BOOL      0x008  /* Memory value is a boolean */
#define MEMOBJ_NULL      0x020  /* Memory value is NULL */
#define MEMOBJ_HASHMAP   0x040  /* Memory value is a hashmap aka 'array' in the PHP jargon */
#define MEMOBJ_OBJ       0x080  /* Memory value is an object [i.e: class instance] */
#define MEMOBJ_RES       0x100  /* Memory value is a resource [User private data] */
#define MEMOBJ_VOID      0x200  /* Pseudo-type: function must not return a value */
#define MEMOBJ_REFERENCE 0x400  /* Memory value hold a reference (64-bit index) of another ph7_value */
#define MEMOBJ_AUX_SPREAD 0x800 /* Stack-only marker: this value is a spread source for the next LOAD_MAP */
#define MEMOBJ_NEVER     0x1000 /* Pseudo-type (return-only): never-returning function must not return at all */
#define MEMOBJ_AUX_NOKEY 0x2000 /* Stack-only marker: absent array-literal key (see PH7_LOADC_NOKEY) */
#define MEMOBJ_AUX_CUFVAL 0x4000 /* Stack-only marker: the ENGINE deliberately handed this by-ref
                                  * argument a by-value copy, so the by-ref binder must NOT raise its
                                  * "could not be passed by reference" Error for it. Two producers:
                                  * call_user_func(), which php warns about and copies; and an
                                  * argument UNPACKED out of a temporary array (`f(...[1])`), whose
                                  * element php binds into a temporary nothing can observe. */
#define MEMOBJ_AUX_DEFERRED 0x8000 /* Stack-only marker (D1): a deferred call argument whose target did
                                    * not exist at load time. The value is NULL; x.pOther carries the
                                    * lazy-lvalue descriptor (a plain-variable name pointer, or an
                                    * element/property descriptor). OP_CALL's VmResolveDeferredArgs
                                    * materializes it for a by-ref parameter or warns+passes NULL for a
                                    * by-value one, clearing this flag. Never survives into a stored
                                    * value: it is part of MEMOBJ_AUX, so MemObjStore strips it. */
#define MEMOBJ_AUX_DEFPATH 0x10000 /* Stack-only marker (D1 commit 2): a deferred call argument that is an
                                    * array-element ($a["k"]) or property ($o->p) lvalue whose target was
                                    * ABSENT at load time. The value is NULL; x.pOther owns a heap
                                    * VmDeferredPath (captured lvalue chain). VmResolveDeferredArgs re-walks
                                    * it in vivify-mode (by-ref) or read+warn-mode (by-value). Unlike
                                    * MEMOBJ_AUX_DEFERRED (a borrowed name pointer), this OWNS heap memory:
                                    * PH7_MemObjRelease frees it at the TOP, before its MEMOBJ_NULL
                                    * short-circuit, so every pop/abort/exception path releases it. Part of
                                    * MEMOBJ_AUX, so MemObjStore strips the flag on copy. */
#define MEMOBJ_AUX_COALSTROFF 0x40000 /* Stack-only marker: this NULL is the peek result of a
                                       * `$s[k] ??= v` over a STRING, and it OWNS a heap
                                       * VmCoalStrOff holding the RAW offset (x.pOther) for the
                                       * OP_NULLC_STORE that follows — which has to write into
                                       * the string OFFSET, and by then the offset value is gone.
                                       * Same ownership contract as MEMOBJ_AUX_DEFPATH:
                                       * PH7_MemObjRelease frees it, so an abandoned statement
                                       * cannot leak it, and it nests (one carrier per pending
                                       * ??= on the operand stack) where a single VM-wide slot
                                       * could not. */
#define MEMOBJ_AUX_MAGICCALL 0x80000 /* Stack-only marker: this callee slot is the engine's own
                                      * __call/__callStatic dispatch, not a callable at all. OP_MEMBER
                                      * sets it (with the receiver/class/original name latched on the
                                      * VM) where a missing or inaccessible method must route through
                                      * the magic handler; OP_CALL sees the mark BEFORE any callable
                                      * decode and runs the packing body directly. It is what replaced
                                      * the "__phl_magic_call" NAME the four OP_MEMBER sites used to
                                      * write into this slot -- a hidden global function that
                                      * function_exists() and get_defined_functions() both reported.
                                      * The slot itself stays NULL-typed. Part of MEMOBJ_AUX, so a
                                      * copy can never carry it. */
#define MEMOBJ_AUX_MEMBERCALL 0x100000 /* Stack-only marker: this callee slot came out of an OP_MEMBER
                                       * method resolution, which already DECIDED the call's
                                       * visibility against the entry it actually chose. OP_CALL's
                                       * own screen must then stand down: it re-derives the method
                                       * from the FUNCTION's name against its declaring class, and
                                       * a trait adaptation splits those apart — `pub as private
                                       * pHi` and `prot as public opened` share one struct name and
                                       * one sVmName with the method they were made from, so the
                                       * re-derivation answered for the ORIGINAL and got the rule
                                       * backwards in both directions. The mark rides the exact
                                       * stack slot the call consumes (like MEMOBJ_AUX_MAGICCALL),
                                       * so it cannot leak to another call the way a VM-wide latch
                                       * could. Part of MEMOBJ_AUX, so a copy can never carry it. */
#define MEMOBJ_AUX_ENGINEFN 0x200000 /* Stack-only marker: this callee STRING is one of the engine's
                                      * own function-table names (`[closure_N]`, and the
                                      * `[__Class@meth_xxxxxxxxxx]` a mounted method is keyed under),
                                      * put there by the ENGINE rather than written by the program.
                                      * It is what lets PH7_VmGetUserFunction refuse those names to a
                                      * script -- function_exists() reported them, and calling a
                                      * method's one underflowed the operand stack -- while the
                                      * engine's own by-name dispatch of the same entries resolves.
                                      * Set by the two SYNTHETIC call builders, which have no OP_MEMBER
                                      * ahead of them to leave a mark: VmCallClassMethodLsb (a method's
                                      * sVmName) and PH7_VmCallUserFunctionWithMap (a Closure unwrapped
                                      * to its `[closure_N]`). The in-line OP_CALL cases carry the same
                                      * verdict in a local instead -- MEMOBJ_AUX_MEMBERCALL for a
                                      * resolved method, the unwrap branch for a closure -- because the
                                      * member mark is consumed before the lookup. Part of MEMOBJ_AUX,
                                      * so a copy can never carry it. */
#define MEMOBJ_AUX_STROFFSET 0x20000 /* Stack-only marker: this value was READ OUT of a string by a
                                      * subscript ($s[1]). It carries the BASE's slot index like any
                                      * other element read, but a string offset is not a slot: php
                                      * refuses to make a reference to one
                                      * ("Cannot create references to/from string offsets"), and
                                      * binding the index anyway aliased the WHOLE STRING — writing
                                      * through the reference replaced it. The reference-binding
                                      * sites test this. Part of MEMOBJ_AUX, so MemObjStore strips
                                      * it: a plain `$c = $s[1]` copy carries nothing. */
#define MEMOBJ_AUX_NATIVEPROP 0x400000 /* Stack-only marker: this value was read out of a NATIVE
                                      * class's handler-backed property (PH7_CLASS_ATTR_NATIVE_SET),
                                      * which is a field of php's own C struct rather than storage a
                                      * script may alias. It says the value carries no slot on
                                      * purpose, so the reference-binding site makes a silent COPY
                                      * instead of raising the "require a variable not a constant"
                                      * diagnostic — php binds `$r = &$i->f` to a temporary and says
                                      * nothing. Part of MEMOBJ_AUX, so a copy can never carry it. */
#define MEMOBJ_STREAMRES 0x1000000 /* This MEMOBJ_RES names a STREAM HANDLE (an io_private),
                                    * and the value holds one of that handle's counted
                                    * references. It marks the VALUE rather than the object
                                    * because the object is the one thing a release cannot
                                    * look at: a Generator's context resource is FREED by its
                                    * own destructor before the slot naming it is released, so
                                    * a probe of the pointer -- at any offset -- is a
                                    * use-after-free. Not part of MEMOBJ_AUX, so it survives a
                                    * store the way the type bits do; MemObjSetType clears it
                                    * with them, so a slot retyped to another resource kind
                                    * cannot inherit it. */
/* Mask of all known types */
#define MEMOBJ_ALL (MEMOBJ_STRING|MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL|MEMOBJ_NULL|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)
/* Scalar variables
 * According to the PHP language reference manual
 *  Scalar variables are those containing an integer, float, string or boolean.
 *  Types array, object and resource are not scalar.
 */
#define MEMOBJ_AUX_REFRET 0x800000 /* Stack-only marker: this value is the result of a call to a
                                    * function DECLARED to return by reference. php raises
                                    * `Only variable references should be returned by reference`
                                    * at the RETURN when such a function has no variable to
                                    * bind, and says nothing more at the call site -- so the
                                    * `Only variables should be assigned by reference` notice,
                                    * which is about a callee that never promised a reference,
                                    * stands down for a value carrying this. */
#define MEMOBJ_POOLFREE 0x1000000  /* NOT a type or a stack marker: pool bookkeeping. This slot is
                                    * ON the value pool's intrusive free list (see VmMemPool), so
                                    * its nIdx word is the link to the next free slot and NOT its
                                    * own index. Set by VmMemPoolFreeSlot, cleared by the
                                    * PH7_MemObjInit every acquire runs and by VmMemPoolTruncate
                                    * when it abandons the chain. It exists to make a double free
                                    * a no-op: the link lives inside the slot, so freeing the same
                                    * index twice would point the head at itself and hand that one
                                    * slot out for the rest of the run. Deliberately survives
                                    * PH7_MemObjRelease, which leaves iFlags alone once a value is
                                    * already MEMOBJ_NULL -- and a slot on the list always is. */
#define MEMOBJ_SCALAR (MEMOBJ_STRING|MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL|MEMOBJ_NULL)
#define MEMOBJ_AUX (MEMOBJ_REFERENCE|MEMOBJ_AUX_SPREAD|MEMOBJ_AUX_NOKEY|MEMOBJ_AUX_CUFVAL|MEMOBJ_AUX_DEFERRED|MEMOBJ_AUX_DEFPATH|MEMOBJ_AUX_STROFFSET|MEMOBJ_AUX_COALSTROFF|MEMOBJ_AUX_MAGICCALL|MEMOBJ_AUX_MEMBERCALL|MEMOBJ_AUX_ENGINEFN|MEMOBJ_AUX_NATIVEPROP|MEMOBJ_AUX_REFRET)
/* Closure-instance flags (ph7_class_instance.iFlags), shared by vm_exec.c's OP_LOAD_FCC
 * and vm_exec_ctx.c's closure machinery. Distinct from CLASS_INSTANCE_DESTROYED 0x001
 * (oo.c) and VM_INSTANCE_DUMPING 0x002, which share the same word. */
/* ph7_class_instance.iFlags bit: this Closure is a bound/static first-class callable and
 * carries $__this/$__scope. Lets the hot plain-closure unwrap skip those attribute lookups.
 * (Distinct from CLASS_INSTANCE_DESTROYED 0x001 and VM_INSTANCE_DUMPING 0x002.) */
#define VM_INSTANCE_FCC_BOUND 0x004
/* ph7_class_instance.iFlags bit: this Closure wraps an __invoke OBJECT, and the engine —
 * not the source — is what named `__invoke` (Closure::fromCallable($obj)). php resolves it
 * the way it resolves `$obj()`, so a non-public __invoke is dispatched rather than denied;
 * `$obj->__invoke(...)` and `[$obj,'__invoke']`, which the SOURCE names, stay denied and
 * never carry this bit. Read by VmClosureUnwrap, which arms the engine's magic latch. */
#define VM_INSTANCE_FCC_INVOKE_OBJ 0x010
/* ph7_class_instance.iFlags bit: this Closure's $__fn names a METHOD of $__this's class (or
 * of $__scope) — `$o->m(...)`, `C::m(...)`, `Closure::fromCallable([$o,'m'])`. Without it the
 * unwrap had to GUESS, by asking whether the class declares a method of that name, and it
 * guessed wrong in both directions: a name the class answers only through __call fell through
 * to the plain-function route and failed with "Call to undefined function m()", and a name
 * that happened to match a global function ran the FUNCTION. A bound plain closure
 * (`function(){…}->bindTo($o)`) never carries this bit, which is what the guess was really
 * trying to detect. */
#define VM_INSTANCE_FCC_METHOD 0x020
/* ph7_class_instance.iFlags bit: this Closure's callee was RESOLVED to a real, directly
 * callable method when the closure was BUILT — the way php resolves one, keeping the
 * function itself rather than a name. No dispatch site may re-decide its visibility against
 * the CALLER: that is what killed an escaped `$this->priv(...)` php runs anywhere. A closure
 * whose creation resolved to the class's __call/__callStatic TRAMPOLINE instead (a missing or
 * inaccessible name on a class that declares one) deliberately does NOT carry the bit — its
 * dispatch has to reach the catch-all, as php's does. */
#define VM_INSTANCE_FCC_SCREENED 0x040
/* ph7_class_instance.iFlags bit: this Closure was minted by the `(...)` SYNTAX -- `$o->m(...)`,
 * `C::m(...)`, `$f(...)` -- rather than by Closure::fromCallable(). The two agree on everything
 * but a call TRAMPOLINE's signature: php builds the syntax's one with a single variadic
 * `...$arguments` and fromCallable's with none, and the debug dump and Reflection both show it.
 * A rebind's clone keeps it. 0x200: 0x001..0x100 are claimed on this word. */
#define VM_INSTANCE_FCC_SYNTAX 0x200
/* ph7_class_instance.iFlags bit: this Closure is a bind/bindTo clone, so its $__this/$__scope
 * are the whole answer to "what is it bound to" -- an EMPTY pair means unbound. A closure
 * expression that no rebind has touched carries neither attribute: its scope and receiver
 * are still where OP_LOAD_CLOSURE put them, on its per-instantiation function. */
#define VM_INSTANCE_FCC_REBOUND 0x400
#define PH7_CLOSURE_UNSCOPED 2 /* bClosureUnbound: no `$this` AND no class scope */
/*
 * The following macro clear the current ph7_value type and replace
 * it with the given one.
 */
#define MemObjSetType(OBJ,TYPE) ((OBJ)->iFlags = ((OBJ)->iFlags&~(MEMOBJ_ALL|MEMOBJ_STREAMRES))|TYPE)
/*
 * Signed 64-bit arithmetic with overflow detection. PHP promotes an integer
 * operation that overflows sxi64 to a floating-point result, so the executor
 * checks for overflow on every +,-,* (and ++/--) and re-runs the operation in
 * double precision when it trips. GCC/Clang expose the __builtin_*_overflow
 * intrinsics (zero cost, no UB); MSVC lacks them, so we fall back to portable
 * implementations defined in memobj.c. Each macro sets *pR to the wrapped
 * result and evaluates to non-zero on overflow.
 */
#if defined(__GNUC__) || defined(__clang__)
#define PH7_ADD_OVERFLOW64(a,b,pR) __builtin_add_overflow((a),(b),(pR))
#define PH7_SUB_OVERFLOW64(a,b,pR) __builtin_sub_overflow((a),(b),(pR))
#define PH7_MUL_OVERFLOW64(a,b,pR) __builtin_mul_overflow((a),(b),(pR))
#else
PH7_PRIVATE int PH7_AddOverflow64(sxi64 a,sxi64 b,sxi64 *pR);
PH7_PRIVATE int PH7_SubOverflow64(sxi64 a,sxi64 b,sxi64 *pR);
PH7_PRIVATE int PH7_MulOverflow64(sxi64 a,sxi64 b,sxi64 *pR);
#define PH7_ADD_OVERFLOW64(a,b,pR) PH7_AddOverflow64((a),(b),(pR))
#define PH7_SUB_OVERFLOW64(a,b,pR) PH7_SubOverflow64((a),(b),(pR))
#define PH7_MUL_OVERFLOW64(a,b,pR) PH7_MulOverflow64((a),(b),(pR))
#endif
/* ph7_value cast method signature */
typedef sxi32 (*ProcMemObjCast)(ph7_value *);
/* Forward reference */
typedef struct ph7_output_consumer ph7_output_consumer;
/*
 * One parameter of a builtin's declared signature, as the shared argument screen
 * (VmEnforceBuiltinArgTypes) needs to see it: the type TEXT, the parameter name, and
 * the two markers the text carries -- `&` for by-reference and a leading `~` for
 * php's stub-versus-body disagreement. Every pointer is INTO zSig, which is static
 * storage; nothing here is copied and nothing here is freed.
 *
 * Getting this out of zSig is a walk -- skip spaces, find the comma that ends the
 * parameter (honouring a quoted default, which can contain one), find the '$', check
 * for a variadic '...', trim the type's trailing spaces and '&'. The screen did that
 * walk for every argument of every builtin call: 18,901,261 parameters on the
 * ecosystem gate's phpcs step, for an answer that is a property of the DECLARATION
 * and cannot change between two calls.
 */
typedef struct VmArgScreenParam VmArgScreenParam;
struct VmArgScreenParam
{
	const char *zType;   /* into zSig; nType 0 means untyped and unscreened */
	const char *zName;   /* into zSig, past the '$' */
	sxu16 nType;
	sxu16 nName;
	sxu8 bByRef;         /* "array &$array" */
	sxu8 bStub;          /* "~Type $p": the builtin raises its own TypeError */
	sxu32 nMask;         /* VMSIG_* -- which arms this declared type has. The screen asks
	                      * that question up to forty-four times per argument, and every
	                      * ask was a split-on-'|' walk over the same text. The bits are
	                      * SET by calling the very functions they replace (see
	                      * VmArgScreenNext), so a bit cannot mean something the walk did
	                      * not say. */
};
/* The arms VmArgScreenParam::nMask records. The first thirteen are VmSigTypeHas() tokens;
 * the last three are the three composite questions the screen asks about a whole type. */
#define VMSIG_MIXED      0x00000001
#define VMSIG_ARRAY      0x00000002
#define VMSIG_ITERABLE   0x00000004
#define VMSIG_CALLABLE   0x00000008
#define VMSIG_OBJECT     0x00000010
#define VMSIG_STRING     0x00000020
#define VMSIG_NULL       0x00000040
#define VMSIG_INT        0x00000080
#define VMSIG_FLOAT      0x00000100
#define VMSIG_BOOL       0x00000200
#define VMSIG_TRUE       0x00000400
#define VMSIG_FALSE      0x00000800
#define VMSIG_RESOURCE   0x00001000
#define VMSIG_CLASS      0x00002000   /* VmSigTypeHasClass: an arm that is not a builtin type */
#define VMSIG_INTONLY    0x00004000   /* VmSigTypeIsIntOnly */
#define VMSIG_ARRAYONLY  0x00008000   /* VmSigTypeIsArrayOnly */
typedef struct ph7_user_func ph7_user_func;
typedef struct ph7_conf ph7_conf;
/*
 * An instance of the following structure store the default VM output
 * consumer and it's private data.
 * Client-programs can register their own output consumer callback
 * via the [PH7_VM_CONFIG_OUTPUT] configuration directive.
 * Please refer to the official documentation for more information
 * on how to register an output consumer callback.
 */
struct ph7_output_consumer
{
	ProcConsumer xConsumer; /* VM output consumer routine */
	void *pUserData;        /* Third argument to xConsumer() */
	ProcConsumer xDef;      /* Default output consumer routine */
	void *pDefData;         /* Third argument to xDef() */
};
/*
 * PH7 engine [i.e: ph7 instance] configuration is stored in
 * an instance of the following structure.
 * Please refer to the official documentation for more information
 * on how to configure your ph7 engine instance.
 */
struct ph7_conf
{
	ProcConsumer xErr;   /* Compile-time error consumer callback (the LOG channel) */
	void *pErrData;      /* Third argument to xErr() */
	ProcConsumer xOut;   /* Program-output consumer for a compile diagnostic's DISPLAY copy
	                      * [PH7_CONFIG_OUTPUT]. The VM's own output consumer does not exist
	                      * yet while the main script compiles, and the display copy is
	                      * program output — falling back to xErr put it on the log stream. */
	void *pOutData;      /* Third argument to xOut() */
	SyBlob sErrConsumer; /* Default error consumer */
	ph7_clock xClock;    /* Optional embedder clock [PH7_CONFIG_CLOCK]; NULL => platform default */
	void *pClockData;    /* Third argument to xClock() */
	sxu32 nMaxInput;     /* Per-compile input byte cap [PH7_CONFIG_MAX_INPUT]; 0 = PH7_MAX_INPUT_SIZE */
	SySet aIniEntry;     /* php.ini directives applied to every VM at birth [PH7_CONFIG_INI_ENTRY]:
	                      * VmIniEntry copies on the ENGINE allocator, replayed by ph7VmInit
	                      * before the unit is compiled. A directive that only ever reached a
	                      * finished VM could not gate that unit's own compile diagnostics:
	                      * ph7_compile_file is what CREATES the VM. */
	int bErrReport;      /* PH7_CONFIG_ERR_REPORT: seed a new VM's reporting mask to E_ALL,
	                      * before the aIniEntry replay so `-d error_reporting=` still wins */
	SyString sIniFile;   /* PH7_CONFIG_INI_FILE: the php.ini file that was read, canonical, on
	                      * the ENGINE allocator. Empty when none was; php_ini_loaded_file()
	                      * answers FALSE then, which is php's own answer to `php -n`. */
};
/*
 * Signature of the C function responsible of expanding constant values.
 */
typedef void (*ProcConstant)(ph7_value *,void *);
/*
 * Each registered constant [i.e: __TIME__, __DATE__, PHP_OS, INT_MAX, etc.] is stored
 * in an instance of the following structure.
 * Please refer to the official documentation for more information
 * on how to create/install foreign constants.
 */
typedef struct ph7_constant ph7_constant;
struct ph7_constant
{
	SyString sName;        /* Constant name, as it was DECLARED -- what
	                        * get_defined_constants() and Reflection answer */
	char *zKey;            /* hConstant key when it differs from sName's bytes
	                        * (a namespaced name, folded -- PH7_VmConstantFetch);
	                        * NULL when the key aliases sName and is freed with it */
	ProcConstant xExpand;  /* Function responsible of expanding constant value */
	void *pUserData;       /* Last argument to xExpand() */
	SyString sFile;        /* Defining file (aliases the VM-lifetime dup in pVm->aFiles);
	                        * nByte == 0 = unknown/engine constant */
	sxu32 nLine;           /* Declaration line for `const`; 0 for define()/engine */
	sxu8 bUserDefined;     /* 1 when created by user code (const / define()):
	                        * Reflection isInternal()/getFileName() input */
	const char *zDeprecated; /* php's reason clause when the SYMBOL is deprecated
	                        * ("8.1, as the constant has no effect"), else NULL.
	                        * Static storage. Naming the constant raises php's
	                        * E_DEPRECATED; LISTING the table does not. */
	SySet aAttrs;          /* Declared #[...] attributes (ph7_attribute records) —
	                        * php 8.5 attributes on `const` statements */	sxu32 nRunGen;         /* pVm->nRunGen when it was last installed: a reused VM
	                        * (PH7_VmReset) lets a define() made by an EARLIER run be
	                        * made again, where php's fresh process would never see it */
};
typedef struct ph7_aux_data ph7_aux_data;
/*
 * Auxiliary data associated with each foreign function is stored
 * in a stack of the following structure.
 * Note that automatic tracked chunks are also stored in an instance
 * of this structure.
 */
struct ph7_aux_data
{
	void *pAuxData; /* Aux data */
};
/* Foreign functions signature */
typedef int (*ProchHostFunction)(ph7_context *,int,ph7_value **);
/*
 * Each installed foreign function is recored in an instance of the following
 * structure.
 * Please refer to the official documentation for more information on how
 * to create/install foreign functions.
 */
/*
 * One name php 8.x deprecated, and the clause it ends the notice with.
 *
 * The SUBJECT is php's own spelling -- `curl_close` for a function,
 * `SplObjectStorage::attach` for a method, where php always names the
 * DECLARING class even for a call through a subclass -- so the raise site
 * needs no class lookup of its own. Static storage, shared by the E_DEPRECATED
 * notice and the export format's `<internal, deprecated:EXT>` tag.
 */
typedef struct ph7_deprecated_name ph7_deprecated_name; /* (body beside PH7_NativeAttrArg) */
struct ph7_user_func
{
	ph7_vm *pVm;              /* VM that own this instance */
	SyString sName;           /* Foreign function name */
	ProchHostFunction xFunc;  /* Implementation of the foreign function */
	void *pUserData;          /* User private data [Refer to the official documentation for more information]*/
	SySet aAux;               /* Stack of auxiliary data [Refer to the official documentation for more information]*/
	sxi16 nMinArg;            /* Minimum required arguments for the PHP-8 ArgumentCountError
	                           * check at the OP_CALL choke point; 0 = no central enforcement
	                           * (the builtin self-validates, or genuinely accepts zero args). */
	sxu8 bAtLeast;            /* 0 -> "expects exactly N", 1 -> "expects at least N" (the
	                           * wording depends on whether the builtin has optional params). */
	sxu8 bHasMaxArg;          /* 0 -> no central too-many-arguments check (the SAFE default: this
	                           * struct is SyZero'd on creation, so an unstamped builtin must mean
	                           * "unenforced", never "accepts at most zero"). 1 -> nMaxArg applies. */
	sxi16 nMaxArg;            /* Maximum accepted arguments when bHasMaxArg; derived from the
	                           * signature. A variadic parameter leaves bHasMaxArg at 0. */
	const char *zSig;         /* PHP-style parameter list ("string $s, int $o = 0") from the
	                           * static signature table, or NULL: ReflectionFunction input for
	                           * internal functions. Points at static storage — never freed. */
	const char *zRet;         /* Return-type text from the same table, or NULL */
	const ph7_deprecated_name *pDeprecated; /* php's deprecation for this name, or NULL. A
	                           * NATIVE method reaches it through ph7_vm_func::pNative, so one
	                           * field covers both a C builtin and a native class method --
	                           * they share this struct and the same OP_CALL block. */
	sxu32 nByRefMask;         /* D1: bit N set => positional parameter N is by-reference (`&$p` in zSig),
	                           * derived once in VmSetBuiltinSignatures. Lets OP_CALL materialize a
	                           * deferred by-ref out-param regardless of how the builtin was reached
	                           * (bare name, dynamic `$f=...`, or callable) — the compile-time
	                           * GenStateByRefBuiltinMask only sees the bare-name case. 0 when unstamped. */
	sxu32 nPathMask;          /* Which of this builtin's arguments php reads with Z_PARAM_PATH,
	                           * so a NUL inside one is a catchable ValueError rather than a
	                           * truncated read. Derived from a ~70-name table, and the two
	                           * questions the shared argument screen used to ask by SCANNING
	                           * that table (and a second one) on every single builtin call.
	                           * Both answers depend on the NAME alone, so they are worked out
	                           * the first time this function is called and kept here. */
	sxu8 bConstruct;          /* This name is a language CONSTRUCT, not a function: php has no
	                           * `empty`, `isset`, `unset`, `eval`, `print`, `include`,
	                           * `include_once`, `require` or `require_once` in its function
	                           * table, and every door that answers about a name says so.
	                           * The record stays -- the compiler dispatches the construct
	                           * through it -- but PH7_VmGetHostFunction hides it from every
	                           * SCRIPT-spelled lookup. See PH7_CALL_CONSTRUCT. */
	sxu8 bSelfChecked;        /* This builtin words its own argument refusals and must not be
	                           * pre-empted by the shared screen (php overloads it on arity, or
	                           * its declared type and its refusal text disagree). */
	sxu8 bScreenStamped;      /* Everything this screen keeps on the record -- nPathMask,
	                           * bSelfChecked, nSigLen and the aSigParam table -- has been
	                           * worked out. The struct is SyZero'd at creation, so 0 means
	                           * "not yet" and never "no".
	                           * Stamped lazily rather than at VM init because a NATIVE
	                           * METHOD's record is reached through ph7_vm_func::pNative and
	                           * is not in the host function table the init pass walks. */
	VmArgScreenParam *aSigParam; /* zSig's parameters, parsed ONCE (see the struct above and
	                           * VmArgScreenStamp). 0 when there are none, or when the
	                           * allocation failed -- the screen then walks the text, which
	                           * is the same code and the same answers, just per call. */
	sxu16 nSigParam;          /* how many aSigParam holds; beyond it the screen stops, which
	                           * is what the walk did at a variadic tail or a malformed row. */
	sxu32 nSigLen;            /* SyStrlen(zSig), worked out with the rest. zSig is a
	                           * literal from aBuiltinSig[] (or a native method's table) and
	                           * is assigned exactly once, so its length is a constant of the
	                           * DECLARATION -- but the shared argument screen measured it on
	                           * every call, which on the ecosystem gate's phpcs step was
	                           * 425,987,828 bytes of strlen across 11,391,725 calls.
	                           * Only meaningful once bScreenStamped. */
};
/*
 * The 'context' argument for an installable function. A pointer to an
 * instance of this structure is the first argument to the routines used
 * implement the foreign functions.
 */
typedef struct VmCallArgMap VmCallArgMap; /* Forward decl; full definition below. */
struct ph7_context
{
	ph7_user_func *pFunc;   /* Function information. */
	ph7_value *pRet;        /* Return value is stored here. */
	SySet sVar;             /* Container of dynamically allocated ph7_values
							 * [i.e: Garbage collection purposes.]
							 */
	SySet sChunk;           /* Track dynamically allocated chunks [ph7_aux_data instance].
							 * [i.e: Garbage collection purposes.]
							 */
	ph7_vm *pVm;            /* Virtual machine that own this context */
	sxi32 iFlags;           /* Call flags (PH7_CTX_CALL_*) */
	sxi32 nThrowRc;         /* Status of a throw this host function raised through
	                         * PH7_VmThrowException (0 when it never threw). The
	                         * OP_CALL boundary re-reads it: a builtin that threw and
	                         * still returned PH7_OK would otherwise let the VM carry
	                         * on inside the try the throw abandoned. See
	                         * VmHostFuncThrowRc(). */
	VmCallArgMap *pArgMap;  /* Call-site named-argument map (or 0). Lets a builtin
	                         * such as call_user_func forward its callers' name:
	                         * arguments to the inner callback. */
	ph7_class_instance *pThis; /* VM_FUNC_NATIVE method only: the receiver, or 0 for a static
	                         * call and for every plain host function. Read through
	                         * PH7_ContextThis(); the reference is owned by the CALLER for the
	                         * duration of the call, so a native body must not unref it. */
	ph7_class *pCalledClass;/* VM_FUNC_NATIVE method only: the class the call was made
	                         * THROUGH (php's late-static-binding target), which for an
	                         * inherited method is the subclass, not the declaring class. 0 for
	                         * a plain host function. */
	ph7_value sThis;        /* Scratch MEMOBJ_OBJ view of pThis, materialized on the first
	                         * PH7_ContextThisValue() call so a native body can reach the
	                         * receiver through the ordinary ph7_value object helpers
	                         * (ph7_object_fetch_attr & co). bThisInit gates the lazy init;
	                         * VmReleaseCallContext tears it down. */
	sxu8 bThisInit;         /* 1 once sThis has been initialized */
	struct PH7_NativePropCtx *pPropCtx; /* Non-zero while this SCRATCH context is running a native
	                         * class's property handler (ph7_class::xProp). A handler shares
	                         * its bodies with the ordinary method path, and those raise a
	                         * refusal by throwing -- which here would run the enclosing catch
	                         * in the middle of the member opcode. With this set the DOM
	                         * refusal helpers RECORD into the hook's context instead, and the
	                         * opcode raises it where the access would have landed. */
};
/* ph7_context::iFlags */
#define PH7_CTX_CALL_DYNAMIC 0x01 /* php's ZEND_CALL_DYNAMIC: this host function was reached
                                   * through a name the program computed (`$n()`), a Closure
                                   * (`compact(...)`, Closure::fromCallable), or an internal
                                   * function driving a callback (array_map, usort,
                                   * Reflection's invoke, a call_user_func php's compiler could
                                   * not fold into a direct call). The six functions that read
                                   * their CALLER's frame (compact, extract, get_defined_vars,
                                   * func_get_args, func_num_args, func_get_arg) refuse such a
                                   * call the way php does -- see PH7_VmForbidDynamicCall. */
#define PH7_CTX_CALL_CT_BOUND 0x02 /* A compiled call naming this host function by a literal
                                   * name php's compiler binds (not unqualified inside a
                                   * namespace), with no spread and no `name:` argument: the
                                   * shape php compiles call_user_func()/_array() into
                                   * ZEND_INIT_USER_CALL for, which screens the callable
                                   * itself (see VmForwardScreen). */
#define PH7_CTX_CALL_FOLDED 0x04 /* php's compiler rewrote THIS call into an opcode of its
                                  * own (strlen, count, array_key_exists, ...), so it has no
                                  * frame and speaks the opcode's words: array_key_exists()'s
                                  * illegal key is the engine's offset Error there and its
                                  * ZPP TypeError through any real call. */
/*
 * Each hashmap entry [i.e: array(4,5,6)] is recorded in an instance
 * of the following structure.
 */
/* Allowed hashmap node key types (iType below) */
#define HASHMAP_INT_NODE   1  /* Node with an int [i.e: 64-bit integer] key */
#define HASHMAP_BLOB_NODE  2  /* Node with a string/BLOB key */
/* Node control flags (iFlags below) */
#define HASHMAP_NODE_FOREIGN_OBJ 0x001 /* Node holds a reference to a foreign ph7_value
                                        * [i.e: array(&var) / $a[] =& $var ] */
/*
 * A string key of up to this many bytes lives INSIDE its node, and xKey.sKey is pointed
 * at it (SXBLOB_STATIC, so nothing grows it and nothing frees it). Every reader still
 * goes through SyBlobData()/SyBlobLength(), so none of the sixty-odd places that read a
 * node's key changed.
 *
 * Why it is free: the node is 96 bytes and the pool serves it out of a 128-byte chunk
 * (96 + the pool's own 8-byte header rounds up), so 24 bytes were already being paid for
 * and thrown away. 96 + 24 = 120, +8 = 128 -- the same chunk, to the byte.
 *
 * Why it is worth having: a string-keyed lookup compares the key bytes through
 * sKey.pBlob, which used to be a SEPARATE allocation somewhere else in the heap. Counted
 * on the ecosystem gate's phpcs step, that is 114,418,815 dereferences to a foreign cache
 * line in one run, for keys averaging 7.7 bytes -- while the three tests in front of them
 * (iType, nHash, length) all live in the node's first cache line. It also deletes one
 * allocation per string-keyed node.
 *
 * A key LONGER than this keeps the old arrangement, so the size is a tuning constant and
 * not a limit. Nothing appends to a node's key after HashmapNewBlobNode builds it -- if
 * that ever changes, the LOCKED blob would silently truncate rather than grow.
 */
#define HASHMAP_NODE_INLINE_KEY 24
struct ph7_hashmap_node
{
	ph7_hashmap *pMap;     /* Hashmap that own this instance */
	sxi32 iType;           /* Node type */
	union{
		sxi64 iKey;        /* Int key */
		SyBlob sKey;       /* Blob key */
	}xKey;
	sxi32 iFlags;          /* Control flags */
	sxu32 nHash;           /* Key hash value */
	sxu32 nValIdx;         /* Value stored in this node */
	ph7_hashmap_node *pNext,*pPrev;               /* Link to other entries [i.e: linear traversal] */
	ph7_hashmap_node *pNextCollide,*pPrevCollide; /* Collision chain */
	char zKey[HASHMAP_NODE_INLINE_KEY];           /* A short blob key, in the node itself */
};
/*
 * Each active hashmap aka array in the PHP jargon is represented
 * by an instance of the following structure.
 */
struct ph7_hashmap
{
	ph7_vm *pVm;                  /* VM that own this instance */
	ph7_hashmap_node **apBucket;  /* Hash bucket */
	/* The first and last inserted entries. Only hashmap.c reads these two
	 * directly; everything else asks PH7_HashmapFirst()/PH7_HashmapLast(),
	 * the one door a storage mode without nodes would answer through. */
	ph7_hashmap_node *pHead;      /* First inserted entry */
	ph7_hashmap_node *pTail;      /* Last inserted entry */
	ph7_hashmap_node *pCurNode;   /* Current entry: the internal pointer. Read outside hashmap.c
	                               * through PH7_HashmapCur(), like the two ends */
	sxu32 nSize;                  /* Bucket size */
	sxu32 nEntry;                 /* Total number of inserted entries */
	sxu32 (*xIntHash)(sxi64);     /* Hash function for int_keys */
	sxu32 (*xBlobHash)(const void *,sxu32); /* Hash function for blob_keys */
	sxi64 iNextIdx;               /* Next available automatically assigned index */
	sxu8 bIntKeySeen;             /* An integer key has been inserted at least once. php 8.3
	                               * carries the auto-index through NEGATIVE keys: the first
	                               * int key sets the next index to key+1 even when negative
	                               * ($a[-4]=x; $a[]=y stores y at -3), where it used to
	                               * restart at 0. Only the FIRST key may move the index
	                               * downwards, hence the flag. */
	sxu8 bCurOff;                 /* The internal pointer (pCur) was walked off an end --
	                               * next()/prev() past it, or the element it stood on
	                               * removed with nothing after it. php's pointer is a bucket
	                               * index left at nNumUsed then, which is exactly where the
	                               * next append lands: the appended element becomes current.
	                               * A pointer an internal walk left at 0 stays 0. */
	sxu8 bVec;                    /* The VECTOR form: no nodes, the keys are 0..nEntry-1 and
	                               * aVec[k] is key k's value slot. Only hashmap.c reads it
	                               * or the two fields below -- see "The vector form" there. */
	sxu32 nVecCap;                /* Slots aVec has room for */
	sxi64 iMaxIntKey;             /* Upper bound on the integer keys this map has held. Read
	                               * only to decide whether the auto-index advance has to
	                               * SCAN for a free slot: it can find one occupied only when
	                               * a key ABOVE the one just inserted exists, which is
	                               * exactly `iNextIdx <= iMaxIntKey`. Without the test every
	                               * int-keyed store paid a failing hash lookup -- `$a[$i]=$i`
	                               * over 200k keys ran 6x slower than `$a[]=$i`, and the
	                               * key-preserving array builtins inherited it. A stale-HIGH
	                               * bound (a key that was since removed, a renumbering) only
	                               * costs an extra scan, so it is never lowered. */
	sxi32 iRef;                   /* Reference count. INVARIANT: the number of
								   * SHARERS for copy-on-write purposes is
								   * iRef minus the by-REFERENCE foreach steps
								   * on pActiveSteps (a by-ref loop iterates
								   * the LIVE map, php semantics) — any future
								   * separate/dup gate must use the discounted
								   * count like PH7_HashmapCowSeparate, never
								   * raw iRef. */
	sxi32 iFlags;                 /* Control flags (see HASHMAP_* below) */
	sxu32 nGcRoot;                /* 1-based row in the collector's root buffer, 0 while unbuffered */
	sxu8 iGcColor;                /* PH7_GC_* -- see vm_gc.c */
	ph7_foreach_step *pActiveSteps; /* foreach steps currently iterating this map
									 * (per-step cursors — PH7_HashmapUnlinkNode
									 * advances any cursor parked on a dying node,
									 * node link re-arms parked cursors) */
	sxu32 *aVec;                  /* The vector form's value slots (bVec) */
};
/*
 * A walk over a map's elements in order (or backwards) that works on either storage
 * form: a vector answers its slots without turning into nodes. An element is its value
 * slot, its node (0 for a vector element) and, without a node, its key. A walk whose
 * map turns into nodes between two steps goes on from the same position.
 */
typedef struct ph7_hashmap_cursor ph7_hashmap_cursor;
struct ph7_hashmap_cursor
{
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNext; /* the node form's next node */
	sxu32 nPos;              /* elements answered so far */
	sxu8 bVec;               /* the walk started on a vector */
	sxu8 bReverse;           /* last element first */
};
typedef struct ph7_hashmap_elem ph7_hashmap_elem;
struct ph7_hashmap_elem
{
	ph7_hashmap_node *pNode; /* 0 for an element of a vector */
	sxu32 nSlot;             /* the value slot */
	sxi64 iKey;              /* a vector element's key (its position) */
};
PH7_PRIVATE void PH7_HashmapCursorInit(ph7_hashmap_cursor *pCur,ph7_hashmap *pMap,int bReverse);
PH7_PRIVATE int PH7_HashmapCursorNext(ph7_hashmap_cursor *pCur,ph7_hashmap_elem *pElem);
PH7_PRIVATE ph7_value * PH7_HashmapElemValue(ph7_hashmap *pMap,ph7_hashmap_elem *pElem);
PH7_PRIVATE void PH7_HashmapElemKey(ph7_hashmap_elem *pElem,ph7_value *pKey);
PH7_PRIVATE int PH7_HashmapElemOwned(ph7_hashmap *pMap,ph7_hashmap_elem *pElem);
PH7_PRIVATE sxi32 PH7_HashmapCopyElemOf(ph7_hashmap *pDest,ph7_value *pKey,ph7_hashmap *pSrc,ph7_hashmap_elem *pElem);
PH7_PRIVATE sxi32 PH7_HashmapInsertElem(ph7_hashmap *pDest,ph7_hashmap *pSrc,ph7_hashmap_elem *pElem,int bPreserve);
PH7_PRIVATE void PH7_HashmapPopLast(ph7_context *pCtx,ph7_hashmap *pMap);
/* Turn a map in the vector form into nodes (a no-op on one that already is). */
PH7_PRIVATE void PH7_HashmapToNodes(ph7_hashmap *pMap);
/* The entry walk's two ends and the internal pointer, for every walker outside
 * hashmap.c. Each one answers a NODE, so a vector turns into nodes first: the walker
 * never sees the form. */
SX_STATIC_INLINE ph7_hashmap_node * PH7_HashmapFirst(ph7_hashmap *pMap)
{
	if( pMap->bVec ){
		PH7_HashmapToNodes(pMap);
	}
	return pMap->pHead;
}
SX_STATIC_INLINE ph7_hashmap_node * PH7_HashmapLast(ph7_hashmap *pMap)
{
	if( pMap->bVec ){
		PH7_HashmapToNodes(pMap);
	}
	return pMap->pTail;
}
SX_STATIC_INLINE ph7_hashmap_node * PH7_HashmapCur(ph7_hashmap *pMap)
{
	if( pMap->bVec ){
		PH7_HashmapToNodes(pMap);
	}
	return pMap->pCurNode;
}

/*
 * Hashmap control flags.
 */
#define HASHMAP_COUNTING 0x01 /* Set during recursive count to detect cycles */
#define HASHMAP_DUMPING  0x02 /* php's GC_PROTECT_RECURSION for an array: set while a
                               * dump is INSIDE this map, so a map that is its own
                               * descendant renders php's *RECURSION* marker instead of
                               * recursing. One bit shared by var_dump, print_r and
                               * var_export, exactly as php shares its own. Read only
                               * through PH7_MemObjDumpIsRecursive(). */
#define HASHMAP_COMPARING 0x04 /* php's GC_PROTECT_RECURSION for an array, worn by the
                               * COMPARISON walk instead of the dump walk. Set on the LEFT
                               * map while PH7_HashmapCmp is inside it, so a map that is
                               * its own descendant is refused with php's
                               * "Nesting level too deep - recursive dependency?" instead
                               * of recursing forever. Only the left one is marked --
                               * zend_hash_compare protects ht1 alone, because a map
                               * reachable from BOTH sides is not a cycle and marking both
                               * would report one. A separate bit from HASHMAP_DUMPING: a
                               * comparison can run a __toString that dumps, and a dump can
                               * run a __toString that compares. */
#define HASHMAP_WALKING 0x08   /* php's GC_PROTECT_RECURSION for an array, worn by
                               * array_walk_recursive() on every NESTED map it is inside
                               * (php leaves the top one unmarked), so a map that is its
                               * own descendant throws php's "Recursion detected". */
#define HASHMAP_EPHEMERON 0x10 /* A WeakMap's value store: each element is held for its KEY
                               * object, not for the map (php's ephemeron), so the cycle
                               * collector walks it from the key (PH7_WeakMapValueNode) and
                               * never from here. */
#define HASHMAP_COMPACTING 0x20 /* php's GC_PROTECT_RECURSION for an array, worn by
                               * compact() on every array of names it is inside (the
                               * top-level argument included), so a list of names that
                               * holds itself throws php's "Recursion detected". */
/* An instance of the following structure is the context
 * for the FOREACH_STEP/FOREACH_INIT VM instructions.
 * Those instructions are used to implement the 'foreach'
 * statement.
 * This structure is made available to these instructions
 * as the P3 operand.
 */
struct ph7_foreach_info
{
	SyString sKey;      /* Key name. Empty otherwise*/
	SyString sValue;    /* Value name */
	SyString sSrc;      /* PH7_4EACH_STEP_VARSRC: the walked variable's name */
	sxi32 iFlags;       /* Control flags */
	SySet aStep;        /* Stack of steps [i.e: ph7_foreach_step instance] */
};
/*
 * One live walk of ONE object's property table.
 *
 * An object's attributes live in a SyHash, and SyHashGetNextEntry() shares a
 * single cursor embedded in the table — which is wrong twice for `foreach`:
 * nested loops over one object rewind each other (an infinite loop, since the
 * inner walk always leaves the cursor at the head), and the cursor is advanced
 * before the body runs, so a body that unset()s the property the walk is about
 * to reach freed the entry the cursor held. This is the object twin of the
 * hashmap's per-loop `ph7_foreach_step::pCursor` + `pActiveSteps` pair: every
 * walker keeps its own position, and the instance keeps the list of walkers so
 * an attribute added or removed under them can fix their cursors up.
 */
typedef struct PH7_AttrIter PH7_AttrIter;
struct PH7_AttrIter
{
	SyHashEntry *pCursor;   /* Next attribute entry to yield; 0 once exhausted */
	PH7_AttrIter *pNextIter;/* Next live walker on the instance */
};
struct ph7_foreach_step
{
	sxi32 iFlags;                   /* Control flags (see below) */
	/* Iterate on those values */
	union {
		ph7_hashmap *pMap;          /* Hashmap [i.e: array in the PHP jargon] iteration
									 * Ex: foreach(array(1,2,3) as $key=>$value){}
									 */
		ph7_class_instance *pThis;  /* Class instance [i.e: object] iteration */
	}xIter;
	ph7_class_instance *pOwner;     /* IteratorAggregate: keeps aggregate alive during foreach */
	ph7_class_instance *pBindVia;   /* By-reference walk of a store php walks in place (an
									 * ArrayIterator, an ArrayObject, a WeakMap): the container
									 * whose element slot, found by key(), the value binds to.
									 * Borrowed -- it is xIter.pThis or pOwner. */
	ph7_hashmap_node *pCursor;      /* Hashmap iteration: this loop's PRIVATE cursor.
									 * php iterates each foreach independently — the map's
									 * shared pCur would make nested loops over one array
									 * rewind each other (infinite loop). */
	struct VmFrame *pFrame;         /* Owning activation's frame (normalized past exception
									 * frames). aStep is per-STATEMENT and shared by every
									 * activation; OP_FOREACH_STEP selects the step whose
									 * pFrame matches the running activation so two suspended
									 * instances of one generator/fiber (or a recursive call)
									 * paused in the same textual foreach cannot clash on
									 * each other's cursor. */
	ph7_foreach_step *pNextActive;  /* Next step on the map's pActiveSteps list */
	ph7_foreach_info *pInfo;        /* The statement this step belongs to. Carried so the OWNING
	                                 * FRAME can tear the step down without knowing which foreach
	                                 * it came from (see pNextFrameStep). */
	ph7_foreach_step *pNextFrameStep;/* Next step owned by the same activation (VmFrame::pForeachSteps).
	                                 * A loop left through break/return/goto/an exception never
	                                 * reaches the "no more entries" arm, so its step used to sit on
	                                 * the per-STATEMENT aStep until the VM died -- reclaimed only if
	                                 * a LATER activation happened to be handed the same frame
	                                 * address. aStep therefore grew without bound, and INIT's
	                                 * linear reclaim scan over it made every foreach in the program
	                                 * quadratic. The frame that owns a step is the one that can
	                                 * always end it: this list is how it finds them. */
	PH7_AttrIter sAttrIter;         /* Object iteration: this loop's PRIVATE cursor over the
	                                 * instance's property table (see PH7_AttrIter) */
	sxu32 nSrcSlot;                 /* PH7_4EACH_STEP_VARSRC: the walked variable's slot. Not
	                                 * held: it is trusted only while the variable's name
	                                 * (ph7_foreach_info::sSrc) still resolves to it */
	sxu32 nVecPos;                  /* PH7_4EACH_STEP_BYPOS over a map in the vector form: the
	                                 * position of the next element, in place of pCursor (read
	                                 * only through PH7_HashmapStepNext) */
};
/* Foreach step control flags */
#define PH7_4EACH_STEP_HASHMAP 0x001 /* Hashmap iteration */
#define PH7_4EACH_STEP_OBJECT  0x002 /* Object  iteration */
#define PH7_4EACH_STEP_KEY     0x004 /* Make Key available */
#define PH7_4EACH_STEP_REF     0x008 /* Pass value by reference not copy */
#define PH7_4EACH_STEP_LIST    0x010 /* Value target is list() — destructure */
#define PH7_4EACH_STEP_ITERATOR 0x020 /* Object implements Iterator */
#define PH7_4EACH_STEP_FIRST    0x040 /* First iteration (skip next() call) */
#define PH7_4EACH_STEP_VARSRC   0x080 /* By-reference walk of a plain variable's array: like
                                       * php's, it walks the VARIABLE, so an array assigned to
                                       * it mid-loop is walked on from its internal pointer, and
                                       * the copy a write separates for it from where it was
                                       * (HashmapCowMoveSteps) */
#define PH7_4EACH_STEP_NOHOLD   0x100 /* The step holds no reference on its map (array_walk's) */
#define PH7_4EACH_STEP_SPLCUR   0x400 /* Not a foreach: an ArrayIterator's OWN position over its store
                                       * (pOwner the object whose store it is), registered so the map
                                       * moves it on a deletion and re-arms it on an append */
#define PH7_4EACH_STEP_BYPOS    0x800 /* A plain by-value foreach, which reads its elements only
                                       * through PH7_HashmapStepNext: it may walk a list by
                                       * position without turning it into nodes */
#define PH7_4EACH_STEP_LETGO    0x1000 /* An Iterator step whose own method threw: its hold on the
                                       * iterator was dropped before the catch ran, as php frees the
                                       * loop's iterator on the way out (VmEndTryWalks); the step
                                       * itself is left for its instruction to tear down */
#define PH7_4EACH_STEP_VALSRC   0x200 /* The subject is a VALUE even if it was read out of a slot (a
                                       * `?->` chain, which php reads as an expression): a by-reference
                                       * walk aliases a copy, never the slot it came from */
/*
 * Each PH7 engine is identified by an instance of the following structure.
 * Please refer to the official documentation for more information
 * on how to configure your PH7 engine instance.
 */
struct ph7
{
	SyMemBackend sAllocator;     /* Low level memory allocation subsystem */
	const ph7_vfs *pVfs;         /* Underlying Virtual File System */
	ph7_conf xConf;              /* Configuration */
#if defined(PH7_ENABLE_THREADS)
	const SyMutexMethods *pMethods;  /* Mutex methods */
	SyMutex *pMutex;                 /* Per-engine mutex */
#endif
	ph7_vm *pVms;      /* List of active VM */
	sxi32 iVm;         /* Total number of active VM */
	ph7 *pNext,*pPrev; /* List of active engines */
	sxu32 nMagic;      /* Sanity check against misuse */
};
/* Code generation data structures */
typedef sxi32 (*ProcErrorGen)(void *,sxi32,sxu32,const char *,...);
typedef struct ph7_expr_node   ph7_expr_node;
typedef struct ph7_expr_op     ph7_expr_op;
typedef struct ph7_gen_state   ph7_gen_state;
/*
 * Lexer trivia sidecar record: a doc-comment (or, later, an attribute
 * group) captured OUT of the token stream, keyed by the index the NEXT
 * real token receives in the chunk's token set. sText points into the
 * raw script buffer — consumers must duplicate before the buffer dies.
 */
typedef struct ph7_trivia ph7_trivia;
struct ph7_trivia
{
	sxu32 nTokIdx;   /* Index of the next real token in the chunk token set */
	sxu8  iKind;     /* PH7_TRIVIA_* */
	SyString sText;  /* Raw span (docblock includes its delimiters) */
	sxu32 nLine;     /* Line the trivia starts on */
	sxu8  iCut;      /* PH7_ATTR_CUT_*: an attribute group with no `]`, cut short */
};
#define PH7_TRIVIA_DOC  1 /* A doc-comment: slash-star-star ... star-slash */
#define PH7_TRIVIA_ATTR 2 /* An attribute group: the span between #[ and its ] */
/* An attribute group the input never closed ends where php's grammar for it stops
 * (lex.c LexAttrGroupWalk), and its record says why, for the chunk's parse error: */
#define PH7_ATTR_CUT_WANT_CLOSE 1 /* at a token where its `]` could have stood */
#define PH7_ATTR_CUT_WANT_NAME  2 /* at a token where only a first name could stand */
#define PH7_ATTR_CUT_AT_END     3 /* at the end of the input, sound so far */
#define PH7_ATTR_CUT_IN_ARGS    4 /* at the end of the input, inside an argument list (the
                                   * expression parser's, judged at compile time) */
/*
 * One compiled attribute argument: an optional name (named argument) and
 * the constant expression's bytecode, evaluated lazily at
 * ReflectionAttribute::getArguments()/newInstance() time (PHP's
 * lazy-instantiation semantics).
 */
typedef struct ph7_attr_arg ph7_attr_arg;
struct ph7_attr_arg
{
	SyString sName;   /* Named-argument name (duplicated); nByte == 0 = positional */
	SySet aByteCode;  /* Compiled expression, OP_DONE(p1=1) terminated (VmInstr) */
	const void *pNativeValue; /* A NATIVE attribute's literal (PH7_NativeConstDef *), or 0.
	                   * php declares `#[Attribute(Attribute::TARGET_CLASS)]` on two of its
	                   * own classes, and a class declared from C has no compiler to emit
	                   * byte-code for the argument — so the value rides as a literal and
	                   * every reader takes this branch when aByteCode is empty. */
};
/*
 * One #[...] attribute as declared: the compile-time-resolved FQN and its
 * argument list.
 */
typedef struct ph7_attribute ph7_attribute;
struct ph7_attribute
{
	SyString sName;   /* Fully-qualified class name (resolved via use imports /
	                   * current namespace at compile time; duplicated) */
	SySet aArgs;      /* ph7_attr_arg records */
	sxu32 nLine;      /* Line the attribute appears on */
};
typedef struct GenBlock        GenBlock;
typedef sxi32 (*ProcLangConstruct)(ph7_gen_state *);
typedef sxi32 (*ProcNodeConstruct)(ph7_gen_state *,sxi32);
/*
 * Each supported operator [i.e: +, -, ==, *, %, >>, >=, new, etc.] is represented
 * by an instance of the following structure.
 * The PH7 parser does not use any external tools and is 100% handcoded.
 * That is, the PH7 parser is thread-safe ,full reentrant, produce consistant
 * compile-time errrors and at least 7 times faster than the standard PHP parser.
 */
struct ph7_expr_op
{
	SyString sOp;   /* String representation of the operator [i.e: "+","*","=="...] */
	sxi32 iOp;      /* Operator ID */
	sxi32 iPrec;    /* Operator precedence: 1 == Highest */
	sxi32 iAssoc;   /* Operator associativity (either left,right or non-associative) */
	sxi32 iVmOp;    /* VM OP code for this operator [i.e: PH7_OP_EQ,PH7_OP_LT,PH7_OP_MUL...]*/
};
/*
 * Each expression node is parsed out and recorded
 * in an instance of the following structure.
 */
struct ph7_expr_node
{
	const ph7_expr_op *pOp;  /* Operator ID or NULL if literal, constant, variable, function or class method call */
	ph7_expr_node *pLeft;    /* Left expression tree */
	ph7_expr_node *pRight;   /* Right expression tree */
	SyToken *pStart;         /* Stream of tokens that belong to this node */
	SyToken *pEnd;           /* End of token stream */
	sxi32 iFlags;            /* Node construct flags */
	ProcNodeConstruct xCode; /* C routine responsible of compiling this node */
	SySet aNodeArgs;         /* Node arguments. Only used by postfix operators [i.e: function call]*/
	SyString sArgName;       /* Named argument label (empty if positional) */
	ph7_expr_node *pCond;    /* Condition: Only used by the ternary operator '?:' */
};
/* Node Construct flags */
#define EXPR_NODE_PRE_INCR    0x01 /* Pre-icrement/decrement [i.e: ++$i,--$j] node */
#define EXPR_NODE_SPREAD      0x02 /* Argument unpacking: ...$expr */
#define EXPR_NODE_NAMED_ARG   0x04 /* Named argument: name: $expr */
#define EXPR_NODE_PARENS      0x08 /* Root of a parenthesized sub-expression */
#define EXPR_NODE_BRACED      0x40 /* The name after `::` written in braces (`C::{$k}`, php 8.3): an
                                    * expression whose VALUE names a class constant */
#define EXPR_NODE_DROPPED     0x20 /* A comma whose RIGHT operand's answer is dropped too: the
                                    * comma list is a statement (a `for` init or step clause) */
#define EXPR_NODE_STATIC_NAME 0x80 /* A static property's computed `${expr}` name an assignment target
                                   * parked ahead of its value (compile.c) */
#define EXPR_NODE_FCC         0x10 /* First-class callable marker: a lone `...` as the
                                    * whole argument list, e.g. f(...) — wrap the callee
                                    * in a Closure instead of calling it. */
/* How many MORE parenthesised groups enclose a PARENS root: `(($a))` is one
 * node marked twice, and its source extent is two tokens wider on each side. */
#define EXPR_NODE_PAREN_SHIFT 16
#define EXPR_NODE_PAREN_EXTRA (0xff << EXPR_NODE_PAREN_SHIFT)
/*
 * A block of instructions is recorded in an instance of the following structure.
 * This structure is used only during compile-time and have no meaning
 * during bytecode execution.
 */
struct GenBlock
{
	ph7_gen_state *pGen;  /* State of the code generator */
	GenBlock *pParent;    /* Upper block or NULL if global */
	sxu32 nFirstInstr;    /* First instruction to execute  */
	sxi32 iFlags;         /* Block control flags (see below) */
	SySet aJumpFix;       /* Jump fixup (JumpFixup instance) */
	void *pUserData;      /* Upper layer private data */
	sxu32 nLoopId;        /* This block's loop/switch id (0 when it is neither) */
	sxu32 nOuterLoopId;   /* Loop/switch that was innermost when this one was entered */
	sxu32 nScopeId;       /* Try/catch scope in effect INSIDE this block (0 = none). An
	                       * exception block mints its own; every other block inherits. */
	sxu32 nOuterScopeId;  /* Scope that was innermost when this block was entered */
	const char *zInnerTail; /* php's ", expecting" tail when a statement its grammar
	                         * takes only at the top level (`const`) opens a statement
	                         * directly in this block: an alternative-syntax if/elseif
	                         * body or a switch's case list name what they wanted; every
	                         * other block, NULL, names nothing */
	/* The following two fields are used only when compiling
	 * the 'do..while()' language construct.
	 */
	sxu8 bPostContinue;    /* TRUE when compiling the do..while() statement */
	SySet aPostContFix;    /* Post-continue jump fix */
};
/*
 * Code generator state is remembered in an instance of the following
 * structure. We put the information in this structure and pass around
 * a pointer to this structure, rather than pass around  all of the
 * information separately. This helps reduce the number of  arguments
 * to generator functions.
 * This structure is used only during compile-time and have no meaning
 * during bytecode execution.
 */
#define PHL_BRACE_CARRY 64
struct ph7_gen_state
{
	ph7_vm *pVm;         /* VM that own this instance */
	SyHash hLiteral;     /* Constant string Literals table */
	SyHash hNumLiteral;  /* Numeric literals table */
	SyHash hVar;         /* Collected variable hashtable */
	GenBlock *pCurrent;  /* Current processed block */
	ph7_class *pCurClass; /* Class/interface/trait/enum whose BODY is currently being compiled
	                       * (0 at top level). Saved/restored around each class-body compiler so
	                       * a nested anonymous class overrides it. Lets a const-expression that
	                       * compiles OUTSIDE any function block — a property default or a
	                       * parameter default — resolve __TRAIT__ to the enclosing trait, which
	                       * the block-chain walk alone cannot see (no func block on the chain). */
	ph7_class *pCurBase; /* The BASE CLASS of pCurClass, known while its body compiles --
	                       * pCurClass->pBase is only filled at inheritance, which runs
	                       * AFTER the body. Saved/restored with pCurClass. 0 for an
	                       * interface (php gives one no `parent` however many it extends)
	                       * and for a trait (which defers the question to composition). */
	GenBlock *pCurClassBlock; /* The block pCurClass's body was entered from. A function block
	                       * at or above it is OUTSIDE that body (a class declared inside a
	                       * function), so its const-expressions are not that function's code.
	                       * Saved/restored with pCurClass. */
	/* Whose SIGNATURE is being parsed, for php's scope-keyword screen -- see iSigScope. */
#define PH7_SIGSCOPE_MEMBER  0
	ph7_class *pDeclDefer; /* the class whose LINK is running, when php links it only where
	                       * its declaration runs: a fatal raised meanwhile is kept on it
	                       * (zDeclFatal) instead of stopping the compile */
	sxu8 bLinkWarn;        /* the E_COMPILE_WARNING being raised is a LINK's (a trait alias
	                        * rule): kept for the declaration point like a link deprecation */
	ph7_class *pAnonDefer; /* ...and the ANONYMOUS class whose link is running: php links it
	                       * where its `new` runs, so the deprecations its link raises are
	                       * kept on it (pDeclDiag). Its fatals are not deferred here. */
	struct ph7_vm_func *pAttrScope; /* the function, method or closure whose attributes (or
	                       * whose parameters' attributes) are compiling: php compiles them
	                       * in that function's op array, so a closure written in one is
	                       * named after it -- `{closure:N\f():3}` -- while pCurrent is
	                       * still pAttrBlock (GenStateClosureName) */
	struct GenBlock *pAttrBlock;
	sxu32 nExprLine;       /* php's CG(zend_lineno) inside a statement: the first line of the
	                       * expression node compiled LAST. An op php emits after its operand
	                       * stands there, not on the token past the operand (PH7_VmEmitInstr);
	                       * 0 between statements. */
	struct ph7_vm_func *pSigFunc; /* the function whose PARAMETER LIST is compiling: its defaults
	                       * name it in __FUNCTION__/__METHOD__ before its block opens */
#define PH7_SIGSCOPE_CLOSURE 1
#define PH7_SIGSCOPE_FUNC    2
	int iSigScope;       /* Whose SIGNATURE is being parsed, for php's scope-keyword screen
	                       * (`self`/`parent`/`static` in a type). Saved and restored around
	                       * each signature, so a nested one answers for itself:
	                       *   PH7_SIGSCOPE_MEMBER  -- a method, property or class constant:
	                       *                          the enclosing class body's scope applies
	                       *   PH7_SIGSCOPE_CLOSURE -- a closure or arrow function: EXEMPT, its
	                       *                          scope is decided when it is bound
	                       *   PH7_SIGSCOPE_FUNC    -- a named function: NO class scope, even
	                       *                          written inside a method body */
	int nNoConstSubst;    /* > 0 while compiling a PARAMETER default: php substitutes no named
	                       * constant there, its engine's own included (only true, false and
	                       * null fold), so Reflection can still name the constant */
	sxu32 nAttrLineHint;  /* ONE-SHOT: the declaration's line for the next GenStateConsumeAttrs
	                       * when its current token is not where it starts (a function's
	                       * name, its `function` keyword a line above) */
	sxu32 nAttrTargetLine; /* while a declaration's attribute groups compile: its own line,
	                       * which php's compile errors in their arguments name
	                       * (CG(zend_lineno) stands on the declaration then) */
	int nConstExpr;       /* > 0 while compiling a CONSTANT EXPRESSION (a constant's value, a
	                       * default, an attribute argument, a case's backing value) outside
	                       * any function body inside it: php folds a `::` operand there
	                       * before it judges it (zend_compile_const_expr_class_const) */
	int iInMemberDefault; /* > 0 while compiling a property/parameter DEFAULT value. Such a
	                       * const-expression belongs to pCurClass, never to a lexically-
	                       * enclosing method, so __TRAIT__ reads pCurClass directly rather than
	                       * walking the block chain (which would leak into the enclosing
	                       * function — e.g. an anonymous class's default inside a trait method). */
	const SyString *pDeclProp; /* the property whose DECLARATION is compiling (its default
	                       * and its hook list), and pDeclPropBlock the block that was
	                       * current then: __PROPERTY__ names it when no function opened
	                       * since -- php's CG(context).active_property_info_name */
	GenBlock *pDeclPropBlock;
	GenBlock sGlobal;    /* Global block */
	ProcConsumer xErr;   /* Error consumer callback */
	void *pErrData;      /* Third argument to xErr() */
	SySet aLabel;        /* Label table */
	SySet aGoto;         /* Gotos table */
	SySet aNullsafeJmp;  /* Pending NULLSAFE_JMP instruction indices (sxu32) */
	SySet aMainStatic;   /* The main script's `static` names (SyString): a second one is php's
	                      * "Duplicate declaration", as it is in a function (ph7_vm_func::aStatic) */
	/* An assignment whose TARGET carries dynamic subscript/property names evaluates them
	 * before the assigned value (php's order) by pushing them first and emitting the access
	 * chain last; while that chain is being emitted these nodes must not be compiled again,
	 * they are read back off the stack with PH7_OP_PICK. Installed for exactly that emission
	 * and saved/restored around it, so a nested assignment answers for itself. */
#define PH7_STORE_KEY_MAX 8
	ph7_expr_node **apStoreKey; /* the parked name expressions, in push order -- the emitting
	                             * frame's own array, borrowed for the length of that emission */
	int nStoreKey;       /* how many are parked (0 = no assignment target is being emitted) */
	ph7_expr_node *pStoreBase; /* ...and which of them is the chain's BASE (`o()->p`,
	                            * `c()::$h`), read back before any container is pushed */
	int iStoreKeyLift;   /* 1 while `??=` READS its target off the parked names: no
	                      * assigned value sits above them yet, so each is one nearer */
	ph7_expr_node *pPreParked; /* a `??=` target whose names its caller already parked:
	                            * the assignment it compiles takes them as they are */
	int bInFramelessNsArgs; /* 1 while compiling the ARGUMENTS of an unqualified namespaced
	                      * call php makes frameless: a namespaced call inside is marked
	                      * never-frameless (VmCallArgMap.bNotFrameless), php's
	                      * in_jmp_frameless_branch. Per function body, like php's. */
	int nCommaExprOk;    /* > 0 while compiling a for() clause, the ONLY place php's grammar
	                      * allows a comma-separated expression list (PH7's comma OPERATOR
	                      * is otherwise a PH7-ism php rejects, and we remove) */
	const ph7_expr_node *pCalleeMember; /* The `->`, `?->` or `::` a call being emitted takes
	                                 * as its callee: a braced NAME php folds to anything but a
	                                 * string is its compile fatal (zend_compile_method_call) */
	const ph7_expr_node *pCalleeDc; /* The `::` a call being emitted takes as its callee
	                      * (GenStateEmitExprCode reads it on entry) */
	SySet *pExprSeen;    /* The nodes extracted so far of the expression being collected
	                      * (set before each ExprExtractNode, which reads it on entry) */
	const char *zClauseCloser; /* When an expression has a trailing token the grammar can't
	                      * absorb, the tree builder names it and, if this is set, says what
	                      * the enclosing construct expected: `;` after `return`, `,`/`;`
	                      * after `echo`, `)` for a for() post clause, `]` inside an array
	                      * literal, and so on. Each construct saves/sets/restores it around
	                      * its expression compile. NULL means "no expecting clause" — php
	                      * prints none for a plain expression statement. */
	SyString sHereSrc;   /* An indented heredoc's body as the SOURCE holds it, while the
	                      * dedented copy stands in pIn->sData (PH7_CompileHereDoc) */
	sxu32 nLoopId;       /* Monotonic id handed to each loop/switch block as it is entered */
	sxu32 nCurLoopId;    /* Innermost loop/switch currently open (0 = none) */
	SySet aLoopParent;   /* aLoopParent[id-1] = enclosing loop id, so the ancestry of any loop
	                      * can be walked after compilation. php's only goto restriction is
	                      * "'goto' into loop or switch statement is disallowed": a jump is
	                      * illegal exactly when the LABEL sits in a loop that does not also
	                      * enclose the GOTO. Both ends record their loop id; the fixup pass
	                      * walks up from the goto's to look for the label's. */
	sxu32 nScopeId;      /* Monotonic id handed to each try/catch/finally block entered */
	sxu32 nCurScopeId;   /* Innermost such block currently open (0 = none) */
	SySet aScope;        /* aScope[id-1] = that block's GenScope: its enclosing scope id and
	                      * its kind. Same shape and purpose as aLoopParent above, for the
	                      * other after-the-fact goto question: a jump out of a try/catch is
	                      * legal exactly when the LABEL's scope also ENCLOSES the goto, and
	                      * what it must unwind on the way is read off the chain between them
	                      * (GenStateJumpScope). Comparing NESTING DEPTHS instead cannot tell
	                      * two sibling trys apart, which let a goto jump into one — skipping
	                      * its OP_LOAD_EXCEPTION, or landing in another bytecode array. */
	SyBlob sWorker;      /* General purpose working buffer */
	SyBlob sErrBuf;      /* Error buffer */
	SyBlob sFirstErr;    /* The BARE text of the FIRST refusal in this unit -- php reports one
	                      * compile-time refusal and stops, and an include's parse error is
	                      * handed to the caller as the message of php's ParseError. */
	sxu32 nFirstErrLine; /* ...and the line it was raised on. */
	sxi32 iFirstErrTrace;  /* ...and its PH7_FATAL_TRACE_* kind: eval() reports that refusal itself */
	sxi8 bFatalHeld;     /* The first refusal is a compile fatal not yet printed: php raises it
	                      * only once the whole file has parsed, so a syntax error further
	                      * down takes its place (PH7_GenFlushHeldFatal). */
	sxi8 bFatalReplay;   /* 1 while PH7_GenFlushHeldFatal prints it */
	sxi8 bFatalArmed;    /* The held fatal's own statement ended in step with the grammar, so
	                      * what the parse says from here is php's and may displace it; a
	                      * complaint made while recovering inside that statement may not. */
	int iHeldTrace;      /* The held fatal's iFatalTrace */
	sxu8 bHeldLocUnknown; /* ...and its bErrLocUnknown */
	int nCompiling;      /* PH7_CompileScript activations open: only inside one is a fatal held */
	sxi8 bRetNotVar;     /* The last EXPR_FLAG_RETURN_REF operand was no variable or call */
	sxi8 bRetVarOnly;    /* ...and it was a variable FETCH, not a call: php checks only a call's
	                      * answer for being a reference at run time (ZEND_RETURNS_FUNCTION) */
	sxi8 iTypeOwner;     /* What the type being parsed declares: 1 a property, 2 a class constant
	                      * (GenStateParseUnionTypeDecl names it when refusing void/never) */
	int bFirstErrCompile;/* ...and it is one php's PARSER throws as a CompileError (see
	                      * PH7_E_COMPILE_THROW), not a ParseError. */
	sxi32 nFatal;        /* Refusals of E_ERROR severity in this unit. php's E_COMPILE_ERROR:
	                      * uncatchable, where a PARSE error is a catchable ParseError -- so
	                      * nErr says the unit failed and this says WHICH WAY. */
	int iFatalTrace;     /* WHICH stack trace php prints under the refusal being raised -- php's
	                      * three phases, and they answer differently:
	                      *   PH7_FATAL_TRACE_COMPILE (0) the compiler refused: the active frames,
	                      *     WITHOUT the include/require/eval that is loading this unit (php
	                      *     raises it before pushing that activation) -- the common case;
	                      *   PH7_FATAL_TRACE_RUNTIME (1) php makes this one at RUN time, so the
	                      *     activation IS on its trace. A class REDECLARATION is the only one:
	                      *     php cannot early-bind a name it already holds, so DECLARE_CLASS
	                      *     reports it;
	                      *   PH7_FATAL_TRACE_NONE (2) php's PARSER refused, while reading a
	                      *     modifier run, before any op array exists -- it prints no trace at
	                      *     all.
	                      * A ONE-SHOT: the call sites that need a non-default set it just before
	                      * raising, and PH7_GenCompileError consumes it. */
	sxi8 bRefElemIsThis; /* One-shot, set by the array-literal `&` element validator: the
	                      * element IS `$this`. php cannot take a reference to it (it is
	                      * not a variable slot there), so the entry copies the object and
	                      * a write through the entry leaves the receiver alone -- where
	                      * an OP_LOAD_REF would alias the receiver and re-point it. */
	int bDeclCheck;      /* Compiling a DEFERRED declaration (conditional, or waiting on an
	                      * autoloader) once at file-compile time ONLY for php's compile-time
	                      * refusals: nothing it names is looked up or bound, nothing is
	                      * installed, and the real compile still happens where it runs. */
	int bDeclQuiet;      /* This unit is such a declaration's REAL compile: its non-fatal
	                      * diagnostics were already printed by the check, so they are not
	                      * printed twice. */
	int bMemberBlockEnd; /* The class-body member just compiled ended at its OWN closing brace
	                      * (a method body, a hook list, a trait-use block), so a `;` after it
	                      * is not its terminator. Read and cleared by the body loop. */
	int bParseThrows;    /* This unit's parse errors are the CALLER's to raise (include/require:
	                      * php throws a ParseError there and prints nothing until it goes
	                      * uncaught). A refusal of E_ERROR severity still prints at once. */
	SyToken *pArrayProbe; /* The `[` of the short array literal being read for its syntax
	                      * alone, ahead of a crossed bracket inside it (0: none). */
	const char *zStackLow;   /* The native stack the compiler recurses on, as the first compile */
	const char *zStackHigh;  /* found it (zStackLow 0: unknown)... */
	const char *zStackFloor; /* ...and the floor below which it recurses no deeper, refusing */
	int bStackOut;       /* ...which it has done: everything unwinds now */
	sxu8 bErrLocUnknown; /* The next diagnostic's location is php's "in Unknown on line 0" (a
	                      * class link refusal php raises with no file in hand) */
	int nParseOnly;      /* > 0 while an operand php PARSES but never compiles is read (a
	                      * `break`/`continue` level): only its parse errors are php's, so
	                      * every other diagnostic the generator would raise is dropped. */
	sxu32 nParseOnlyFatal; /* ...and how many compile fatals were dropped that way: a reader
	                      * told "refused" learns whether the grammar was (`int|int $v`). */
	struct VmClassObligeSet *pOblige; /* Where the class being linked records a variance
	                      * pair only a class nothing has loaded can decide (0: nowhere, and
	                      * the pair is accepted). php declares such a class when its
	                      * statement RUNS and settles the pair there (PH7_OP_CLASS_OBLIGE). */
	int bObligeRun;      /* ...and that settling, at run time: an unresolved pair is final. */
	ph7_class *pDeclClass; /* The class the declaration just compiled installed (0: none). */
	SyBlob sNamespace;   /* Current namespace path (e.g. "App\\Models") */
	SyHash hUseImports;      /* use imports: short alias -> FQN (classes) */
	SyHash hUseFuncImports;  /* use function imports: short alias -> FQN */
	SyHash hUseConstImports; /* use const imports: short alias -> FQN */
	SyHash hSeenClass;       /* FQNs of the classes DECLARED so far in this compile unit */
	SyHash hSeenFunc;        /* FQNs of the functions DECLARED so far in this compile unit
	                          * (both: php refuses an import a declaration already took;
	                          * a namespace switch clears them with the import tables) */
	SyHash hSeenConst;       /* ...and the `const` declarations, keyed CASE-SENSITIVELY on
	                          * the FQN as written (see GenStateAddImport) */
	SyToken *pIn;        /* Current processed token */
	SyToken *pEnd;       /* Last token in the stream */
	sxu32 nErr;          /* Total number of compilation error */
	SyToken *pRawIn;     /* Current processed raw token */
	SyToken *pRawEnd;    /* Last raw token in the stream */
	SySet   *pTokenSet;  /* Token containers */
	sxi8 bStrictTypes;       /* Current file's strict_types mode (0 = weak/unset, 1 = strict) */
	sxi8 bCatchEndsInTick;   /* the catch body just compiled ended in a tick... */
	sxi8 bSkipTick;          /* ...so the statement just compiled (a try with no finally)
	                          * ends in one too, as php sees it: no tick after it */
	sxi32 nTicks;            /* php's FC(declarables).ticks: the `declare(ticks=N)` in force for
	                          * the code being compiled, 0 for none (per FILE, like strict_types) */
	sxi8 bStrictTypesLocked; /* 1 once the current file has emitted any non-declare, non-empty
	                          * top-level statement (php's zend_is_first_statement with nops allowed) */
	sxi8 bEncodingLocked;    /* ...and once it has any top-level statement but a declare, an empty
	                          * `;` included: declare(encoding) allows no nop before it */
	sxi8 bNsNamed;           /* php's FC(current_namespace): a NAMED namespace is in effect */
	sxi8 bNsBracketed;       /* php's FC(has_bracketed_namespaces): this file used `namespace X { }` */
	sxi8 bInNsBlock;         /* php's FC(in_namespace): the cursor is inside such a block */
	sxu32 nNsBraceLine;      /* ...and the line of that block's `{` */
	sxi8 bTopListNext;       /* the brace block PH7_CompileBlock opens next is GEN_BLOCK_TOPLIST */
	sxi8 bChunkAtEof;        /* 1 when the PHP chunk being compiled ran into the end of the
	                          * FILE rather than being closed by a `?>`. php reads the closing
	                          * tag as a statement terminator, so only this chunk can leave one
	                          * unfinished -- and that is a parse error there. */
	sxi8 bInputDone;         /* GenStateNextChunk found no PHP chunk left: what wants a token
	                          * now meets the end of the input, past the `?>` that closed the
	                          * last chunk (php's `;` there was taken as a statement) */
	sxi8 bAttrParseOnly;     /* GenStateAttrGroupRefused judges php's PARSER only: none of the
	                          * attribute compiler's refusals, which come after the parse */
	sxi8 bChunkLast;         /* The same fact with nothing standing it down: bChunkAtEof is
	                          * cleared while a `{` is open, and a bracket the input never
	                          * closes still has to know the input ended. */
	sxu32 nChunkCloseLine;   /* Line the `?>` that closed the chunk sits on (0: the input's end
	                          * closed it): where php names the `;` that tag stands for */
	sxu32 nChunkEofLine;     /* Line the chunk's end-of-input sits on -- its last line, which is
	                          * NOT the last TOKEN's line when trailing blank lines follow. php
	                          * reports `unexpected end of file` at the former. */
	SyToken *pUntermStr;     /* A quoted string the input ends inside (0: none), whose own sentence
	                          * waits for the parse to reach it (GenStateUntermStrEof) */
	sxu32 nUntermComment;    /* Line of a block comment the input ends inside (0: none): php's
	                          * scanner says so only when the parser asks for a token past the
	                          * last one, so a refusal at a real token goes first */
	SyToken *pBlockCloser;   /* The `}` of the brace block the statement being compiled was cut
	                          * at (PH7_CompileBlock): a statement with no `;` before it is php's
	                          * parse error AT that brace. 0 outside such a statement. */
	sxi32 nBraceNet;         /* `{` minus `}` over every chunk of the unit tokenized so far.
	                          * php's scanner refuses a `{` still open at the end of the file
	                          * ahead of whatever statement its parser was inside. */
	sxu32 aBraceCarry[PHL_BRACE_CARRY]; /* Lines of the `{` the unit's EARLIER chunks left open,
	                          * innermost last -- the bottom of php's scanner stack under the
	                          * chunk being compiled. Only a `{` outlives a `?>` in a program
	                          * php accepts. Entries past the cap are counted, not kept. */
	sxi32 nBraceCarry;
	sxi8 bHalted;            /* 1 once `__halt_compiler();` has been compiled in this file:
	                          * everything after it -- the rest of the chunk, every later chunk
	                          * and every byte of inline text between them -- is DATA, and the
	                          * chunk loop stops. */
	sxi8 bHaltSeen;          /* 1 when the file HAS a halt (found by the pre-scan below, which
	                          * runs before any of it compiles because the offset may be read
	                          * ahead of the statement that sets it). */
	sxu32 nHaltOffset;       /* What `__COMPILER_HALT_OFFSET__` expands to: the byte offset in
	                          * the FILE just past the halt statement's `;` -- a shebang line
	                          * this compiler skipped included, since php counts from the first
	                          * byte on disk. Meaningful only while bHaltSeen. */
	const char *zScriptBase; /* First byte of the whole script, for the offset above. */
	const char *zScriptEnd;  /* ...and one past its last */
	sxi8 bListSrcNotRef;     /* 1 while compiling the TARGET list of an assignment whose SOURCE
	                          * cannot hold a reference (`[&$r] = [7];`). php checks this at
	                          * compile time, where it still knows what the right-hand side was
	                          * written as; by the time a by-ref entry is emitted the source is
	                          * an anonymous value on the stack, so the answer is carried here.
	                          * 2: it can, but a `?->` in its chain may cut it short
	                          * (`[&$r] = $o?->p;`). A foreach `as` list has no such source and
	                          * leaves it clear. */
	sxi8 bListSrcCall;       /* 1 while compiling the TARGET list of an assignment whose SOURCE is
	                          * a CALL: php compiles it, but each by-reference fetch out of a
	                          * value that is no reference notices and reads instead
	                          * (VM_IDX_CTX_LIST_W_CALL). */
	sxi8 bInGenerator;       /* ROOT C: 1 while compiling a generator function body (a yield appears at
	                          * this function's own level). Gates inline try/catch/finally so `yield`
	                          * inside a catch/finally suspends correctly; non-generators keep the
	                          * legacy detached-mini-program path. Saved/restored across nested funcs. */
	SySet aTrivia;       /* Trivia sidecar for the current chunk (ph7_trivia records from the
	                      * main-chunk tokenize calls; reset with the token set) */
	SySet *pTriviaSet;   /* The token set aTrivia's indexes count in: a re-tokenized span
	                      * (an attribute group's arguments) has none of its own */
	SySet aCastDepr;     /* The chunk's non-canonical casts (GenCastDepr), held until php's
	                      * scanner would have reached them: a parse error before one
	                      * means it is never announced (GenFlushCastDepr). */
	sxi8 bCastFlush;     /* 1 while GenFlushCastDepr is emitting the held casts */
	SySet aHeldDiag;     /* Compile-phase warnings/deprecations of the units compiling
	                      * (GenHeldDiag): php compiles only a file that PARSED, so a
	                      * parse error anywhere in the unit means none of them is said */
	sxu32 nParseErr;     /* Parse errors the unit compiling has met */
	sxi8 bScanDiag;      /* 1 while a diagnostic of php's SCANNER is raised (said as met) */
	SyString sPendingDoc;/* Docblock immediately preceding the statement being dispatched;
	                      * consumed by the declaration compilers, discarded at the next
	                      * statement boundary (points into the raw script buffer) */
	SySet aPendingAttrs; /* Attribute-group trivia (ph7_trivia) bound to the statement being
	                      * dispatched; unlike docs, PHP requires attributes to be adjacent,
	                      * so this resets at every boundary */
	SyString sPendingClosureName; /* php's `{closure:SCOPE:LINE}` name built for the closure
	                      * whose body GenStateCompileFunc is about to compile. The caller
	                      * knows the 'function' keyword's LINE and the ENCLOSING scope; the
	                      * name must be on the ph7_vm_func before the body compiles, because
	                      * __FUNCTION__ inside it resolves at compile time. Consumed (and
	                      * cleared) the moment the function state is initialized. */
	SyString sPendingClosureScope; /* ...and the CLASS that closure belongs to, when it was written
	                               * inside a method (or inside a closure that was). php prefixes an
	                               * argument diagnostic with it -- `C::{closure:C::m():5}` -- and
	                               * the name above cannot be taken apart for it: a top-level
	                               * closure's is a FILE PATH, which may hold a `::` of its own. */
};
/* Forward references */
typedef struct ph7_vm_func_closure_env ph7_vm_func_closure_env;
typedef struct ph7_vm_func_static_var  ph7_vm_func_static_var;
typedef struct ph7_vm_func_arg ph7_vm_func_arg;
typedef struct ph7_vm_func ph7_vm_func;
/*
 * One ACTIVE include/require/eval, as php reports it in a backtrace: a frame whose
 * function is the construct's name, whose file and line are the CALL SITE, and whose
 * single argument is the unit being loaded.
 */
#define PH7_FATAL_TRACE_COMPILE 0 /* see ph7_gen_state::iFatalTrace */
#define PH7_FATAL_TRACE_RUNTIME 1
#define PH7_FATAL_TRACE_NONE    2
#define PH7_FATAL_TRACE_NATIVE  3 /* RUNTIME, raised inside a C builtin: its frame is #0 */
/*
 * A compile refusal php's PARSER raises by throwing a CompileError (the modifier
 * rules, `__HALT_COMPILER()` off the outermost scope): to PH7_GenCompileError it is
 * a parse error in everything but its class -- it stops the unit without being the
 * uncatchable E_COMPILE_ERROR, so eval() and include hand it to the caller as a
 * catchable CompileError -- and an uncaught one prints as php's "Fatal error" line
 * with no trace. Not a php error level.
 */
#define PH7_E_COMPILE_THROW     0x40000
typedef struct VmIncFrame VmIncFrame;
struct VmIncFrame
{
	void *pFrame;      /* the VmFrame this activation was started from -- where it belongs in
	                    * the walk (php's trace is ordered by activation, and an include is
	                    * INNER to the function that wrote it) */
	SyString sFile;    /* the file the construct is written in ... */
	sxu32 nLine;       /* ...and the line */
	SyString sPath;    /* the unit being loaded: php's single argument for the frame, rendered
	                    * as `'...'`. Empty for eval(), which php shows argument-less. */
	const char *zName; /* "include" / "include_once" / "require" / "require_once" / "eval" */
	sxu8 bOpening;     /* the construct is still OPENING its file: a frame for what runs
	                    * meanwhile (a wrapper's stream_open(), a warning's handler), not
	                    * a unit whose top-level code is running (PH7_VmExecutingUnitFile) */
	struct VmNativeCall *pNat; /* the running INTERNAL function that loaded the unit itself
	                    * (spl_autoload()), or 0 for a construct. php has no include frame
	                    * then -- the builtin, and whatever internal call reached for it,
	                    * are the frames, so the walk renders those records here instead. */
};
typedef struct VmFrame VmFrame;
typedef struct VmInstr VmInstr;   /* defined below; a frame names the body it is numbered for */
/* How many of a body's variables get a NUMBER (see VmFrame's aLocalSlot and
 * VmNumberLocals). The frame's 512-byte pool bucket has 136 bytes spare once the
 * struct's named fields are laid out; a code pointer takes 8 of them and 28 slots
 * take the other 112, with room left over -- raising it past 32 reallocates every
 * frame out of the 512-byte bucket into the 1024-byte one, which is a doubling of
 * the engine's per-activation memory for the tail of the distribution. A static scan
 * of the ecosystem gate's phpcs sources puts 98% of function bodies at 28 distinct
 * variable names or fewer, and a body with more than that still numbers its 28
 * most-REFERENCED ones -- so the cap costs the tail its cold names, not its hot ones. */
#define PH7_VAR_SLOT_MAX 28
/* Chains in ph7_vm::apIdleOperandStack. A parked operand stack is reusable only by a
 * call of EXACTLY its slot count, so the count picks the chain: `nCap & (N-1)`, with
 * the exact size still checked on each node (sizes sharing the low bits share a
 * chain). Sixty-four heads over a pool capped at 256 buffers is ~4 compares. */
#define PH7_STACK_POOL_BUCKETS 64
struct VmFrame
{
	VmFrame *pParent; /* Parent frame or NULL if global scope */
	void *pUserData;  /* Upper layer private data associated with this frame */
	ph7_class_instance *pThis; /* Current class instance [i.e: the '$this' variable].NULL otherwise */
	ph7_class_instance *pClosureObj; /* The Closure this activation was called through, held until
	                           * it ends (pVm->pCallClosure); NULL otherwise */
	ph7_class *pBoundScope; /* Closure::bindTo/call scope override for private/protected access (Increment 2) */
	ph7_class *pSelfClass;  /* The class this activation was reached THROUGH (php's called-scope):
	                         * the receiver's class for an instance call, the named class for a
	                         * static one, 0 for a plain function. Only a trait method needs it --
	                         * its declaring class is the TRAIT, and the class php composed it
	                         * into is found by walking this one's ancestry (a STATIC trait method
	                         * has no $this to walk from). */
	SySet sLocal;     /* Local variables container (VmSlot instance) */
	ph7_vm *pVm;      /* VM that own this frame */
	SyHash hVar;      /* Variable hashtable for fast lookup */
	SySet sArg;       /* Function arguments container */
	SySet sRef;       /* Local reference table (VmSlot instance) */
	SySet aDupName;   /* The variable NAMES this activation copied for hVar's keys (char *):
	                   * a dynamic `$$n`, an extract()ed key, an argument past the formals.
	                   * Every other key is a compiler-interned name; these go with the frame. */
	sxi32 iFlags;     /* Frame configuration flags (See below)*/
	sxu32 iExceptionJump; /* Exception jump destination */
	ph7_value sRet;   /* Deferred catch/finally `return` value targeting THIS body frame */
	int bHasRet;      /* TRUE when sRet holds a live pending return */
	sxu32 nRetGen;    /* Bumped on every sRet write (see VmThrowException finally path) */
	sxu32 nCatchJmpPc;/* Pending loop jump parked by a break/continue that left a DETACHED catch
	                   * mini-program (OP_CATCH_JMP): its target pc in this body frame's
	                   * bytecode, 0 when none is armed. The sibling of bHasRet/sRet — the same
	                   * park-here, act-at-the-landing-pad contract, cleared by the same
	                   * VmClearFramePending. Consumed by the owning try's OP_POP_EXCEPTION. */
	sxu16 nCatchJmpLevels;/* Detached-container boundaries still to leave before it is taken */
	sxu16 nCatchJmpCross; /* Enclosing try activations to drain (run their finally) before it */
	sxu32 nCallLine;  /* Line of the OP_CALL that pushed this frame (0 for the global frame).
	                   * debug_backtrace() reports a frame's line as the line of the call
	                   * SITE, not of the code running inside it. */
	SyString sCallFile;/* ...and the FILE that call site is in, captured when the frame is
	                   * pushed. It cannot be derived afterwards: the caller's own file is the
	                   * defining file of the CALLER's function, and for a call made by
	                   * top-level code it is whichever included unit was executing THEN --
	                   * the include stack has moved on by the time a trace is taken. Aliases
	                   * a VM-lifetime string (a function's sFile, or an aFiles entry). */
	SyString *pNativeCaller;/* When VM_FRAME_NATIVE_CALLER is set: the name of the INTERNAL
	                   * function that reached for this callback (pVm->pCalleeName at the
	                   * dispatch, which aliases the host function's own sName and so lives
	                   * as long as the VM). php shows that builtin as a FRAME OF ITS OWN in
	                   * a backtrace, carrying the userland call site, while the callback's
	                   * own frame carries no file or line at all -- see VmBuildBacktrace. */
	ph7_class_instance *pNativeCallerThis;/* ...and, when that internal function is a METHOD,
	                   * its receiver: the trace frame then names the receiver's class
	                   * (`Fiber->start()`) and, under PROVIDE_OBJECT, the object. Borrowed:
	                   * the running method's own $this keeps it alive for as long as this
	                   * frame is on the chain. Only a fiber's body frame sets it today. */
	struct VmNativeCall *pNativeCallerRec;/* ...and a fiber body's: the running record of the
	                   * Fiber method that entered it last, whose arguments the trace frame
	                   * lists. Borrowed from that method's C stack, so valid only while it
	                   * runs -- re-stamped on every entry, cleared before the one entry no
	                   * Fiber method makes (the unwind of an abandoned fiber). */
	ph7_foreach_step *pForeachSteps; /* Foreach steps this activation still owns, newest first.
	                   * Every step OP_FOREACH_INIT pushes is linked here and unlinked by the one
	                   * teardown door (VmForeachStepUnlink); whatever is left when the frame dies
	                   * is released with it. Without this a broken loop's step outlived its
	                   * activation for the life of the VM -- ~140 bytes plus a retain of the
	                   * subject each -- and INIT's reclaim scan walked every one of them. */
	struct ph7_foreach_info *pBusyWalk; /* The foreach statement whose OP_FOREACH_INIT/STEP this
	                   * activation is executing right now (its iterator may be running user
	                   * code). A throw's walk ending (VmEndTryWalks) leaves that walk to the
	                   * instruction, which releases it itself when the call fails. */
	int nActualArgs;  /* Actual call arity (band A #4): how many arguments the CALLER passed,
	                   * stamped by the OP_CALL / generator-fiber install sites; -1 when
	                   * unknown (non-call frames) - func_num_args()/func_get_args() then fall
	                   * back to the installed-formals count. Unlike sArg this excludes
	                   * defaulted params and counts variadic-packed args individually. */
	/* Where this activation's variables live, BY NUMBER: aLocalSlot[k] is the value
	 * slot the body's k-th variable name is bound to, plus one (0 = not resolved yet).
	 * The number comes from the bytecode, not from the name -- VmNumberLocals walks a
	 * body once and writes each variable instruction's number into its nSite -- so a
	 * read is an array index and a name is hashed at most ONCE per activation instead
	 * of once per access.
	 *
	 * It replaced an eight-entry memo keyed by the name's ADDRESS, which missed 28.5%
	 * of reads on the ecosystem gate's phpcs step and whose misses were LUCK: the
	 * entry a name landed in depended on where the compiler's pool happened to intern
	 * it, so the same commit measured 343.6M, 349.4M and 414.0M frame lookups in three
	 * builds. A number the bytecode carries has none of that in it.
	 *
	 * pCodeBase is what makes a number MEAN anything: it is the instruction array this
	 * frame's numbers were assigned against, so a body sharing the frame but not the
	 * numbering -- an include, an eval, a default-argument mini-program -- is told
	 * apart by one compare and falls back to the hash. Emptied by the three doors that
	 * can move a name to another slot -- PH7_VmBindVarSlot, PH7_VmRebindVarSlot and
	 * VmUnsetVarByNameEx -- see VmVarMemoFlush. */
	const VmInstr *pCodeBase;             /* the body aLocalSlot is numbered for, 0 = none */
	sxu32 aLocalSlot[PH7_VAR_SLOT_MAX];   /* slot index + 1, 0 = this name is unresolved here */
};
/*
 * One INTERNAL function or method that is RUNNING right now.
 *
 * php gives every internal call an execute_data of its own, so a throw raised
 * inside a C body leaves a trace frame naming that body -- `#0 file(line):
 * str_repeat()`, `#0 file(line): SplFileObject->__construct()`. PHL pushes no
 * VmFrame for a native call, so the trace started at the CALLER and a program
 * reading it saw `#0 {main}` where php names the function that failed.
 *
 * The records live on the C stack of the dispatch that entered them (no
 * allocation), chained newest-first through pVm->pNativeCall. pFrame is the
 * userland activation that was current at entry, which is what says whether the
 * caller was bytecode or another internal function: a record whose predecessor
 * shares its pFrame was reached from inside that predecessor, and php prints
 * such a frame with NO file and NO line at all (`#0 [internal function]:
 * str_repeat()` under `array_map('str_repeat', ...)`).
 */
typedef struct VmNativeCall VmNativeCall;
struct VmNativeCall
{
	SyString *pName;        /* the internal function's or method's own name */
	ph7_class *pClass;      /* declaring class for a native METHOD, 0 for a function */
	int bStatic;            /* a method declared static: php's separator is `::` */
	sxu32 nLine;            /* the line the call was WRITTEN on (pVm->nCurLine at entry) */
	void *pFrame;           /* VmFrame current at entry -- borrowed, never dereferenced */
	int bElided;            /* a call_user_func/_array php's compiler folded away: it has
	                         * no frame in php's trace, so the walks step over it (set by
	                         * the forward itself once it knows; see VmNativeCallPrev) */
	int bFrameless;         /* a call php's compiler turns into a FRAMELESS one (a literal
	                         * `implode($s, $a)`): php pushes no frame for it, so what it
	                         * calls back is called from the USER frame -- its trace still
	                         * names the builtin, but the callee binds in the caller's mode
	                         * and its diagnostics name the call site (PH7_VmCallUserFunction) */
	VmNativeCall *pPrev;    /* the internal call this one was made from, or 0 */
	void *pCoroSide;        /* the fiber context whose stack the record was made on
	                         * (pVm->pCoroCtx at entry; 0 on the main stack): VmCoroRun
	                         * re-links the outermost one of a fiber to its resumer */
	sxu32 nIncDepth;        /* how many include/require/eval activations were running at
	                         * entry. Code an INTERNAL function loads (spl_autoload()) runs in
	                         * its caller's activation, so two records sharing pFrame are one
	                         * nest of internal calls only when this matches too. */
	ph7_value **apArg;      /* the arguments as bound, for a trace's `args` -- borrowed from
	                         * the dispatch's own vector, so read live, the way php reads its
	                         * frame's (a by-reference array shows what the body did to it
	                         * so far); 0 until the screens above the C body are passed */
	int nArg;
	const SyString *aArgName; /* ...and, when a variadic took named extras, a name per entry
	                         * of apArg (empty for a positional one): nArgAll entries then */
	int nArgAll;
	int bSiteless;          /* called by the engine with NO PHP frame under it (a shutdown
	                         * function, the exception handler, named as an internal
	                         * function): php's `[internal function]` with no file or line,
	                         * and what it raises is `in [no active file]:0` */
};
#define VM_FRAME_EXCEPTION  0x01 /* Special Exception frame */
#define VM_FRAME_THROW      0x02 /* An exception was thrown */
#define VM_FRAME_CATCH      0x04 /* Catch frame */
#define VM_FRAME_NATIVE_CALLER 0x08 /* This activation was entered by an INTERNAL function
                                  * reaching for a userland callback (array_map, usort,
                                  * array_walk, preg_replace_callback, a shutdown function,
                                  * Reflection's invoke), so there is no userland call SITE
                                  * above it. php asks the same question of
                                  * prev_execute_data -- and it asks about the frame
                                  * IMMEDIATELY above, never walking past an internal one --
                                  * to decide whether an argument diagnostic ends with
                                  * `, called in FILE on line N`.
                                  *
                                  * Set from the SAME latch (bCallbackWeak) that binds such
                                  * a call's arguments weakly, and the two dispatches that
                                  * do not set it are the two php also treats as userland:
                                  * call_user_func()/call_user_func_array(), whose frame
                                  * php's compiler elides, and the AUTOLOAD call, which php
                                  * makes on behalf of the code that named the class and
                                  * whose diagnostic names that code's file and line. */
#define VM_FRAME_FIBER      0x10 /* The body frame of a Fiber (VmNewExecCtx's, bytecode body
                                  * or the trampoline's transparent one). php runs a fiber's
                                  * body as a callback of whichever Fiber method entered it
                                  * LAST -- start(), resume() or throw() -- so a trace shows
                                  * the body with no file or line and that method as a frame
                                  * of its own at the resumer's site. pNativeCaller and
                                  * pNativeCallerThis name it, re-stamped on every entry;
                                  * unlike VM_FRAME_NATIVE_CALLER this says nothing about how
                                  * the body's ARGUMENTS were bound. */
#define VM_FRAME_NATIVE_TRACE 0x20 /* An INTERNAL function running in the frame above asked
                                  * for this activation, but php makes the call on behalf of
                                  * the code that called that function: an AUTOLOADER a
                                  * builtin triggered (class_exists(), is_a(), `new
                                  * ReflectionClass`). php's trace gives the builtin a frame
                                  * of its own and this one no file or line, exactly as for
                                  * VM_FRAME_NATIVE_CALLER -- but the argument binding, the
                                  * `, called in FILE on line N` tail and the too-few wording
                                  * all stay the caller's, which is why it is a bit of its
                                  * own. pNativeCaller names the builtin. */
#define VM_FRAME_UNSCOPED   0x40 /* A rebind gave this closure activation NO class scope
                                  * (`bindTo(null, null)` with no `$this`): `self::`,
                                  * `static::` and the private members of the class it was
                                  * written in are out of reach, as at the top level. */
/*
 * One entry of a userland handler STACK (set_error_handler /
 * set_exception_handler). php's stack has no depth limit and every entry is a
 * real one -- the `null` a reset pushes included -- so each restore brings back
 * exactly what the matching set replaced, and nothing under it is lost.
 */
typedef struct VmHandlerSlot VmHandlerSlot;
struct VmHandlerSlot {
	ph7_value sCb;   /* the saved handler, MEMOBJ_NULL for a reset entry */
	sxi64 iLevels;   /* its set_error_handler() $error_levels (E_ALL elsewhere) */
};
/*
 * php 8's E_ALL. The default of error_reporting() AND of set_error_handler()'s
 * $error_levels, so both read it from here (E_STRICT/2048 left the set in php 8).
 */
#define PH7_E_ALL_MASK 30719
/*
 * Suspendable execution context.
 * Used by Fiber and Generator to save/restore execution state.
 */
typedef struct ph7_exec_ctx ph7_exec_ctx;
/* Execution context states */
#define PH7_CTX_STATE_CREATED    0  /* Allocated but never started */
#define PH7_CTX_STATE_RUNNING    1  /* Currently executing */
#define PH7_CTX_STATE_SUSPENDED  2  /* Paused at suspend point */
#define PH7_CTX_STATE_COMPLETED  3  /* Returned normally */
#define PH7_CTX_STATE_CLOSED     4  /* Destroyed */
/*
 * REAL COROUTINE STACKS.
 *
 * A `Fiber::suspend()` reached through a C->PHP callback -- `array_map()`'s
 * callback, a `usort()` comparator, `call_user_func()`, `preg_replace_callback()`
 * -- has to park the C frame of the builtin's own loop along with the PHP one.
 * The trampoline cannot: it flattens PHP->PHP calls into records inside ONE
 * native VmByteCodeExec activation, and a builtin's loop is a real C activation
 * above it. php switches native stacks; so does this. A fiber body runs on its
 * OWN C stack, a suspend switches back to the resumer's, and everything between
 * the two -- builtin frames, mini-programs, eval'd code, catch/finally bodies --
 * simply stays where it is.
 *
 * Three ways to switch, in preference order:
 *
 *  - Win32 fibers on Windows. The OS owns the stack and the switch.
 *  - A HAND-WRITTEN switch on x86-64 ELF: six callee-saved registers, the two
 *    floating-point control words, and the stack pointer. It is preferred over
 *    ucontext for a reason that is not speed: ASan intercepts `swapcontext` and
 *    prints "ASan doesn't fully support makecontext/swapcontext functions"
 *    unconditionally on the first call, which lands in the middle of every .phpt
 *    an ASan build runs -- and the ASan corpora are a gate. Owning the switch
 *    also drops the sigprocmask syscall glibc's swapcontext makes.
 *  - `<ucontext.h>` on the other unixes. Correct everywhere it exists; only an
 *    ASan build on such a platform sees that warning, and none is gated.
 *
 * Elsewhere (the ESP32 port; anything with no ucontext in its libc)
 * PH7_CORO_STACK is undefined, fibers keep the record-parking path, and a
 * suspend across a C boundary keeps raising the FiberError it raised before.
 * PH7_DISABLE_CORO_STACK forces that fallback; PH7_DISABLE_CORO_ASM keeps the
 * coroutine stacks but takes ucontext instead of the written switch (the escape
 * hatch if a CET shadow stack is ever turned on by default -- glibc's
 * swapcontext knows about it and a bare `ret` to a seeded frame does not).
 */
#if !defined(PH7_DISABLE_CORO_STACK)
# if defined(__WINNT__)
#  define PH7_CORO_STACK 1
#  define PH7_CORO_WIN32 1
# elif defined(__x86_64__) && defined(__ELF__) && !defined(PH7_DISABLE_CORO_ASM) \
    && (defined(__GNUC__) || defined(__clang__))
#  define PH7_CORO_STACK 1
#  define PH7_CORO_ASM_X64 1
# elif defined(__linux__) || defined(__GLIBC__) || defined(__APPLE__) \
    || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
#  define PH7_CORO_STACK 1
#  define PH7_CORO_UCONTEXT 1
# endif
#endif
#ifdef PH7_CORO_STACK
/* The switchable native stack itself (vm_exec_ctx.c owns the definition: a
 * mapping plus whatever the chosen backend needs to point at it -- two saved
 * stack pointers, a ucontext_t pair, or one Win32 fiber handle). */
typedef struct VmCoro VmCoro;
/*
 * What "which side is running" means to the VM, swapped at every stack switch.
 *
 * A suspended fiber's C frames stay FROZEN, so every piece of VM state such a
 * frame reaches for -- a scalar it saved a copy of and will restore when it
 * eventually unwinds, or a stack it recorded an index into -- has to travel
 * with the fiber instead of leaking into the resumer.
 *
 * Swapping is symmetric: switching in saves the resumer's set and installs the
 * fiber's, switching out does the reverse, so a value the fiber never touches
 * comes back to the resumer unchanged either way. A fresh fiber inherits the
 * resumer's scalars, except the ones that describe the C STACK or the three
 * stacks it owns privately -- it gets a new one of each (VmCoroStateInit).
 *
 * The frame CHAIN is deliberately not here: the ordinary attach/detach a body
 * run already does (VmStartCtx / VmSuspendCtxDetach / VmFinishCtxRun) moves it,
 * and pCoroTop alone records where inside the fiber to come back to.
 */
typedef struct VmCoroVmState VmCoroVmState;
struct VmCoroVmState
{
	/* The three stacks a coroutine used to park SLICES of. With a real stack the
	 * fiber owns them OUTRIGHT: its frozen C activations recorded absolute floors
	 * into these sets (an activation's nExceptionBase, nFinallyActBase) as C
	 * LOCALS on the fiber's own stack, which nothing can reach to rebase — so the
	 * sets must never shift under them. A private set never does, and the fiber
	 * resumes at whatever depth the resumer happens to be at with no rebasing at
	 * all. An exception the fiber body does not catch therefore leaves the body
	 * as a status rather than finding the RESUMER's handler from inside the
	 * fiber's frames, which is php's model too (it is re-raised at start()/
	 * resume()). */
	SySet aException;            /* pVm->aException: this side's live try handlers */
	SySet aFinallyAction;        /* ...its pending finally actions */
	SySet aSelf;                 /* ...and its self::/static:: class stack */
	/* Then every scalar a frozen C frame has a saved copy of. A suspended fiber's
	 * frames stay put, so each of these has to travel with the fiber rather than
	 * leak into the resumer -- and come back untouched when the fiber is resumed. */
	int nVmExecDepth;            /* native activations live on THIS C stack */
	int nRecursionDepth;         /* PHP call depth this side has open */
	sxu32 nCurLine;              /* saved+restored per native activation (VmByteCodeExec) */
	sxi32 nBoundaryRc;           /* likewise: the parked C-boundary throw status */
	SyString *pCalleeName;       /* the three the OP_CALL native branch saves around xFunc */
	SyString *pNativeFrameName;
	int bHostDiscard;
	int nErrSuppress;            /* '@' depth: a suspend inside `@f()` must not mute the resumer */
	int nErrSilence;             /* '@' windows open (see ph7_vm.nErrSilence) */
	sxi32 iErrMask;              /* php's fiber switch saves EG(error_reporting): each side */
	int bErrReport;              /* keeps its own level, and a fiber starts at the caller's */
	int nExceptDepth;
	int nExcCtorDepth;
	int nMuteThrow;              /* the muted / speculative / const-eval windows: all three are */
	int nSpeculative;            /* C regions with a matched decrement the fiber has not reached */
	sxi32 nConstEvalDepth;
	sxu32 nLazyInitLine;         /* and the lazy-initializer line override, which is depth-keyed */
	sxi32 nLazyInitDepth;        /* on nVmExecDepth and so is meaningless on the other stack */
	int nObDepth;                /* "inside an output handler": the handler's C frame is on one
	                              * stack only, so ob_get_level() must answer for the side asking */
	sxu32 nObActive;
	VmFrame *pObFrame;
	ph7_exec_ctx *pCoroCtx;      /* which fiber's stack this side is (NULL for a resumer) */
	ph7_exec_ctx *pActiveCtx;    /* the context running on this side: the fiber, or a
	                              * generator it was inside when it suspended */
	sxu32 nThrowFence;           /* the throw fence is a depth into THIS side's aException: */
	ph7_class_instance *pFencedExc; /* one set around a release that resumes or destroys a
	                              * fiber means nothing on the fiber's own handler stack */
	struct VmExecLink *pExecLink;  /* the dispatch chain: its links are C locals of THIS
	                              * stack's activations (a fiber's starts empty) */
};
#endif /* PH7_CORO_STACK */
struct ph7_exec_ctx
{
	ph7_vm *pVm;              /* Owning VM */
	ph7_vm_func *pFunc;       /* The function being executed */
	VmFrame *pFrame;          /* Detached execution frame */
	ph7_value *pStack;        /* Private operand stack */
	sxu32 nStackCap;          /* Its allocated slot count (VmNewOperandStack size); grows
	                           * with pStack when an OP_SPREAD in this body reallocs it */
	sxu32 nStackOrig;         /* The ORIGINAL (ungrown) capacity — fixed at creation and used
	                           * to seed each resume's headroom reference, so a spread inside a
	                           * yield loop can't ratchet the stack up across resumes */
	sxi32 nTos;               /* Saved top-of-stack index */
	sxi32 pc;                 /* Saved program counter (resume point) */
	sxi32 iState;             /* One of PH7_CTX_STATE_* */
	sxu8 bThrew;              /* The body ENDED by letting an exception escape. php keeps the two
	                           * apart: such a fiber is terminated like any other, but getReturn()
	                           * says it threw rather than that it has not returned. */
	sxu8 bUnboundThis;        /* The body is a Closure a rebind left with no `$this`: the receiver
	                           * its function captured where it was created is not installed. */
	ph7_value sSuspendValue;  /* Value passed out via Fiber::suspend() / yield */
	ph7_value sRetValue;      /* Final return value */
	sxu32 nExceptionBase;     /* Exception-stack depth below this body's own handlers
	                           * (caller depth); refreshed at each resume */
	SySet aSavedException;    /* This body's own exception handlers (ph7_exception*),
	                           * parked here while suspended so a generator/fiber that
	                           * suspends inside a try does not corrupt the caller's
	                           * exception stack */
	SySet aSavedFinally;      /* ROOT C: this body's own pending finally actions
	                           * (VmFinallyAction), parked while suspended so a generator
	                           * that yields inside a finally reached by return/break/rethrow
	                           * does not leave its record on the shared VM stack (where an
	                           * out-of-order-resumed sibling generator would mis-pop it) */
	sxu32 nFinallyBase;       /* aFinallyAction depth below this body's own records */
	SySet aSavedSelf;         /* Stage 4: this coroutine's own aSelf (self::/static::)
	                           * entries, parked while suspended (ph7_class* pointers) */
	sxu32 nSelfBase;          /* aSelf depth below this coroutine's own pushes */
	ph7_class *pLsbClass;     /* The late-static-binding class the body runs under, captured
	                           * when the coroutine was CREATED. A generator body resumes long
	                           * after the call that made it returned, so pVm->aSelf no longer
	                           * carries the class the method was called through and `static::`
	                           * inside the body answered "Class \"static\" not found" -- for
	                           * `new static`, `static::method()` and `static::class` alike.
	                           * php binds the called scope to the generator at creation and
	                           * restores it on every resume; this is that scope. Borrowed. */
	SySet aByRefArg;          /* Caller slots (sxu32) this body's by-REFERENCE parameters
	                           * alias. The body outlives its caller's frame, so whichever
	                           * of the two dies last releases the slot: the caller's
	                           * teardown counts this frame's name as a holder and skips it,
	                           * and this ctx's teardown asks PH7_VmReleaseUnheldSlot once
	                           * its own names are gone. */
	void *pPrivate;           /* Generator wrapper (ph7_generator*) or NULL for fibers */
	ph7_class_instance *pHeldClosure; /* A FINISHED generator's Closure: php's generator keeps
	                           * its function -- and so the Closure it was called through --
	                           * until the Generator object goes, not until the body ends
	                           * (a WeakReference to it still answers). One reference. */
	ph7_class_instance *pInjected; /* Generator::throw() inject-at-yield: exception to raise at
	                                * the suspended yield on the next resume, or NULL. One-shot:
	                                * consumed (cleared) by the loop-top inject check. Holds a
	                                * reference for the duration of the resume. */
	sxu8 bNoFrameClose;            /* ...and that close came from the shutdown pass, with no PHP
	                                * frame under it: php's trace names the body's resumer
	                                * `[internal function]` (VmGeneratorStampEntry) */
	sxu8 bClosing;                 /* Set while VmCloseCtx force-drives this suspended generator's
	                                * pending `finally` blocks at destruction (unset / out-of-scope
	                                * / GC before completion). The body-resume entry redirects into
	                                * the innermost open try's finally chain instead of resuming at
	                                * the yield, and OP_YIELD raises PHP's "Cannot yield from finally
	                                * in a force-closed generator". Stays set for the whole close run. */
	/* `yield from` delegation state — per generator instance, so independent
	 * instances never clash (unlike the shared foreach aStep). */
	ph7_value sDelegate;             /* The iterable being delegated (kept alive) */
	ph7_hashmap_node *pDelegateNode; /* Array cursor: next node to read, else 0 */
	sxi32 iDelegateState;            /* 0=inactive, 1=array, 2=iterator, 3=generator */
	/* BYTECODE stage 4: deep Fiber::suspend() record-segment parking. */
	void *pParkedSegment;            /* VmParkedSegment* (opaque here): the trampoline
	                                  * record chain + innermost activation parked when a
	                                  * suspend fires inside a nested PHP call; NULL when
	                                  * suspended at the body level (pc/nTos above suffice) */
	int nBodyExecDepth;              /* pVm->nVmExecDepth of this ctx's body invocation. A
	                                  * suspend at a DEEPER native depth is inside a C->PHP
	                                  * callback (usort comparator, etc.) and cannot park
	                                  * across the native frame — it raises a catchable
	                                  * FiberError instead. Only meaningful on the fallback
	                                  * path: a fiber running on its own stack (pCoro != 0)
	                                  * suspends from any depth. */
#ifdef PH7_CORO_STACK
	VmCoro *pCoro;                   /* This fiber's own native stack, or NULL: generators never
	                                  * take one (a `yield` is lexically in the body, so it never
	                                  * crosses a C frame), and neither does a fiber on a build
	                                  * with no stack-switch primitive. */
	VmCoroVmState sSaved;            /* The fiber side's VM state while the resumer runs */
	VmNativeCall *pCoroNativeTop;    /* The fiber's innermost internal-call record when it
	                                  * last switched out (VmCoroRun re-links its chain) */
	VmNativeCall *pCoroLinkedTo;     /* ...and the resumer record its outermost one chains to:
	                                  * the one current at the last switch in */
	VmCoroVmState sHost;             /* The resumer's, while the fiber runs */
	VmFrame *pCoroTop;               /* pVm->pFrame at the suspend the fiber is parked on --
	                                  * its innermost callee or open-try wrapper, which the
	                                  * resume makes current again so the frozen stack picks
	                                  * up where it stopped. The frame chain itself is not
	                                  * swapped: the ordinary attach/detach around a body run
	                                  * already moves it. */
	sxi32 iCoroRc;                   /* What the body invocation returned, read by the resumer
	                                  * after the final switch back (SXRET_OK / PH7_ABORT /
	                                  * PH7_EXCEPTION); PH7_SUSPEND is never stored — a suspend
	                                  * is a switch, not a return. */
	sxu8 bCoroDone;                  /* The body ran off its end: the stack is spent and must
	                                  * not be switched into again. */
	sxu8 bCoroGraceful;              /* ...and the unwind is php's graceful exit, run by the
	                                  * Fiber object's own destructor: the parked suspend
	                                  * throws a VM_INSTANCE_GRACEFUL_EXIT instead, so the
	                                  * body's finally blocks run. A suspend reached from one
	                                  * of them is refused (Fiber::suspend). */
	sxu8 bCoroKill;                  /* Set by the teardown before the last switch in: the
	                                  * suspend the fiber is parked on returns PH7_ABORT instead
	                                  * of a value, so its C frames unwind and free what they own
	                                  * rather than being freed underneath. */
	ph7_value sTramp;                /* The callable a body with no bytecode of its own is (a
	                                  * generator function, an internal function, a name routed
	                                  * through __call/__callStatic), run through the ordinary
	                                  * callback dispatch on this stack instead; NULL otherwise. */
	ph7_value *aTrampArg;            /* Its arguments, owned: the start() slots they came from
	                                  * are gone by the time a suspended callee reads them again */
	sxu32 nTrampArg;
	VmCallArgMap *pTrampMap;         /* start()'s named-argument map; read only by the first
	                                  * switch in, which start() itself is still waiting on */
	sxu8 bTramp;
	ph7_class_instance *pEscaped;    /* A throw the body did not catch. A fiber on its own stack
	                                  * has its own handler stack, so an unmatched throw is not
	                                  * "uncaught" -- it LEAVES the fiber, and php re-raises it
	                                  * at the start()/resume() that ran the body. This carries
	                                  * the instance across (holding a reference) for
	                                  * VmFiberRaiseEscaped to re-throw in the resumer's frame. */
#endif /* PH7_CORO_STACK */
};
/* Special return code from VmByteCodeExec signaling fiber suspension */
#define PH7_SUSPEND  0x100
/*
 * Generator wrapper around ph7_exec_ctx.
 * Adds yield key tracking on top of the suspendable execution context.
 */
typedef struct ph7_generator ph7_generator;
struct ph7_generator
{
	ph7_exec_ctx *pCtx;       /* Execution context (allocated separately) */
	ph7_value sYieldValue;    /* Last yielded value (for current()) */
	ph7_value sYieldKey;      /* Last yielded key (for key()) */
	sxi64 iImplicitKey;       /* Auto-increment key counter */
	sxu32 nYieldIdx;          /* A `function &` generator: the slot the last value was
	                           * yielded FROM, which a by-reference foreach binds to;
	                           * SXU32_HIGH when it yielded no variable. */
	sxu8 bAtFirstYield;       /* php's ZEND_GENERATOR_AT_FIRST_YIELD: set when the
	                           * PRIMING run suspends, cleared by every resume after
	                           * it. It is the whole of php's rewind rule — a
	                           * generator that has moved past its first yield, or
	                           * finished, cannot be rewound. */
};
/*
 * Output control buffer entry.
 */
typedef struct VmObEntry VmObEntry;
struct VmObEntry
{
	ph7_value sCallback; /* User defined callback */
	SyBlob sOB;          /* Output buffer consumer (RAW bytes: php runs the
	                      * handler on the way OUT, not on the way in) */
	ph7_int64 iFlags;    /* PH7_OB_* below, php's own numeric values. 64 bits wide
	                      * because php stores whatever it was given (minus the two
	                      * nibbles it reserves) and reports it back verbatim. */
	ph7_int64 nChunk;    /* ob_start()'s $chunk_size (0 or negative: buffer
	                      * everything). 64 bits: php accepts a chunk larger than a
	                      * 32-bit count and reports it back. */
	/* An INTERNAL handler (php's php_output_start_internal): a C function run on
	 * the buffer's bytes for each operation, under its own name -- the URL
	 * rewriter's "URL-Rewriter". 0 for a userland or default buffer. */
	void (*xNative)(ph7_vm *pVm,const char *zIn,sxu32 nIn,int iPhase,SyBlob *pOut);
	const char *zNativeName;
	ph7_int64 nSize;     /* php's ALLOCATION for this buffer, which ob_get_status()
	                      * reports: 16 KB, or the chunk size rounded up to 4 KB, and
	                      * grown by php's own rule on each write. Tracked rather than
	                      * derived because the answer depends on how the bytes
	                      * ARRIVED — 40 writes of 1000 give 49152 where one write of
	                      * 40000 gives 40960. */
};
/*
 * Output-handler flags and phases. These are php's own values: the first group is
 * what ob_get_status() reports in its `flags` entry, the second what the handler
 * receives as its `$phase` argument.
 */
#define PH7_OB_USER      0x0001 /* Handler is a userland callback */
#define PH7_OB_CLEANABLE 0x0010
#define PH7_OB_FLUSHABLE 0x0020
#define PH7_OB_REMOVABLE 0x0040
#define PH7_OB_STDFLAGS  0x0070
#define PH7_OB_STARTED   0x1000 /* Handler has been invoked at least once */
#define PH7_OB_DISABLED  0x2000 /* Handler answered FALSE: never called again */
#define PH7_OB_PROCESSED 0x4000 /* Handler has produced output */
#define PH7_OB_PRODUCED  0x8000 /* Something wrote into this buffer while a handler ran */
/* What ob_start() keeps of the $flags it is given: everything except the phase
 * nibble and the state nibble, which are the engine's own to set. */
#define PH7_OB_FLAGMASK  (~(ph7_int64)0xF00F)
/* Phases (an op, plus PH7_OB_START until the handler has run once) */
#define PH7_OB_WRITE 0
#define PH7_OB_START 1
#define PH7_OB_CLEAN 2
#define PH7_OB_FLUSH 4
#define PH7_OB_FINAL 8
/*
 * mt_srand()/srand()'s $mode. php compares the argument against MT_RAND_PHP for
 * EQUALITY, so every other value — including an out-of-range one — selects the
 * standard generator.
 */
/* stream_wrapper_register()'s $flags: php defines this one bit. A wrapper that
 * declares itself a URL is the one allow_url_fopen and allow_url_include gate. */
#define PH7_STREAM_IS_URL 1
/*
 * The rest of the streamWrapper protocol's vocabulary, in php's own numbers.
 *
 * USE_PATH / IGNORE_URL / REPORT_ERRORS / MUST_SEEK are the `$options` bits
 * stream_open() is handed; URL_STAT_LINK / URL_STAT_QUIET are url_stat()'s
 * `$flags` (LINK means lstat, QUIET means report a miss in silence), and NOCACHE
 * rides beside them on every ask php's stat family makes because php's own
 * one-entry stat cache sits ABOVE that door; MKDIR_RECURSIVE is mkdir()'s;
 * META_* names the verb stream_metadata() is asked for; the OPTION_ and BUFFER_
 * pair belong to stream_set_option(), and CAST_ to stream_cast().
 */
#define PH7_STREAM_USE_PATH           1
#define PH7_STREAM_IGNORE_URL         2
#define PH7_STREAM_REPORT_ERRORS      8
#define PH7_STREAM_MUST_SEEK          16
#define PH7_URL_STAT_LINK             1
#define PH7_URL_STAT_QUIET            2
#define PH7_URL_STAT_NOCACHE          4
#define PH7_STREAM_MKDIR_RECURSIVE    1
#define PH7_STREAM_META_TOUCH         1
#define PH7_STREAM_META_OWNER_NAME    2
#define PH7_STREAM_META_OWNER         3
#define PH7_STREAM_META_GROUP_NAME    4
#define PH7_STREAM_META_GROUP         5
#define PH7_STREAM_META_ACCESS        6
#define PH7_STREAM_OPTION_BLOCKING    1
#define PH7_STREAM_OPTION_READ_BUFFER 2
#define PH7_STREAM_OPTION_WRITE_BUFFER 3
#define PH7_STREAM_OPTION_READ_TIMEOUT 4
#define PH7_STREAM_BUFFER_NONE        0
#define PH7_STREAM_BUFFER_LINE        1
#define PH7_STREAM_BUFFER_FULL        2
#define PH7_STREAM_CAST_AS_STREAM     0
#define PH7_STREAM_CAST_FOR_SELECT    3
/*
 * What PH7_StreamUserUrlStat() answered: the wrapper filled the record, the
 * wrapper declined, or no userland wrapper owns this path at all (the caller then
 * asks the VFS exactly as it always did).
 */
#define PHL_URLSTAT_OK      0
#define PHL_URLSTAT_FAIL    1
#define PHL_URLSTAT_NOWRAP (-1)
/*
 * Which member of the stat family is asking. php routes them all through one
 * `php_stat`, and the code decides three things: the flags the wrapper is handed,
 * whether a miss is silent, and which of the thirteen fields answers.
 * The seven QUIET ones come first on purpose -- that ORDER is the test.
 */
#define PH7_STAT_ASK_EXISTS   0
#define PH7_STAT_ASK_IS_FILE  1
#define PH7_STAT_ASK_IS_DIR   2
#define PH7_STAT_ASK_IS_LINK  3
#define PH7_STAT_ASK_IS_R     4
#define PH7_STAT_ASK_IS_W     5
#define PH7_STAT_ASK_IS_X     6
#define PH7_STAT_ASK_SIZE     7
#define PH7_STAT_ASK_ATIME    8
#define PH7_STAT_ASK_MTIME    9
#define PH7_STAT_ASK_CTIME    10
#define PH7_STAT_ASK_OWNER    11
#define PH7_STAT_ASK_GROUP    12
#define PH7_STAT_ASK_INODE    13
#define PH7_STAT_ASK_PERMS    14
#define PH7_STAT_ASK_TYPE     15
#define PH7_STAT_ASK_STAT     16
#define PH7_STAT_ASK_LSTAT    17
/* php's S_IFMT decode, spelled in octal so it means the same on every port. */
#define PH7_S_IFMT   0170000
#define PH7_S_IFIFO  0010000
#define PH7_S_IFCHR  0020000
#define PH7_S_IFDIR  0040000
#define PH7_S_IFBLK  0060000
#define PH7_S_IFREG  0100000
#define PH7_S_IFLNK  0120000
#define PH7_S_IFSOCK 0140000
/* stream_socket_client()'s $flags. CONNECT is its default; without it php
 * creates no socket at all. PERSISTENT is what pfsockopen() means, and is the
 * only one that changes what a second call ANSWERS. */
#define PH7_STREAM_CLIENT_PERSISTENT    1
#define PH7_STREAM_CLIENT_ASYNC_CONNECT 2
#define PH7_STREAM_CLIENT_CONNECT       4
/* One live persistent socket: php's registry key is the address the opener was
 * given, spelling included ("localhost:80" and "127.0.0.1:80" are two). The
 * handle itself is the VFS's io_private, declared with the rest of that layer. */
typedef struct io_private io_private;
typedef struct VmPersistSock VmPersistSock;
struct VmPersistSock
{
	char zKey[320];
	io_private *pDev;
};
/* stream_socket_server()'s $flags. php keeps the two apart because a DATAGRAM
 * server is bound and never listens; LISTEN is what makes a bound socket a
 * stream server, and dropping it leaves a socket nothing can connect to. */
#define PH7_STREAM_SERVER_BIND   4
#define PH7_STREAM_SERVER_LISTEN 8
/* stream_socket_shutdown()'s $mode and the recvfrom/sendto flags: php's own
 * numbering, which is NOT the OS's (MSG_OOB and MSG_PEEK are mapped in net.c). */
#define PH7_STREAM_SHUT_RD   0
#define PH7_STREAM_SHUT_WR   1
#define PH7_STREAM_SHUT_RDWR 2
#define PH7_STREAM_OOB       1
#define PH7_STREAM_PEEK      2
#define PH7_MT_RAND_MT19937 0
#define PH7_MT_RAND_PHP     1
/*
 * HTTP response header entry.
 * Stored in ph7_vm.aResponseHeaders (a SySet of VmResponseHeader).
 */
typedef struct VmResponseHeader VmResponseHeader;
struct VmResponseHeader
{
	SyString sName;   /* Header name (e.g. "Content-Type"), case-preserving */
	SyString sValue;  /* Header value (e.g. "text/html") */
	SyString sRaw;    /* what followed the colon, byte for byte, which is what php
	                   * sends and headers_list() reports ("CONTENT-TYPE:   x") */
	int bBare;        /* a header() line with no colon at all: php keeps and sends
	                   * it as written, and no name ever matches it */
};
/*
 * Each collected function argument is recorded in an instance
 * of the following structure.
 * Note that as an extension, PH7 implements full type hinting
 * which mean that any function can have it's own signature.
 * Example:
 *      function foo(int $a,string $b,float $c,ClassInstance $d){}
 * This is how the powerful function overloading mechanism is
 * implemented.
 * Note that as an extension, PH7 allow function arguments to have
 * any complex default value associated with them unlike the standard
 * PHP engine.
 * Example:
 *    function foo(int $a = rand() & 1023){}
 *    now, when foo is called without arguments [i.e: foo()] the
 *    $a variable (first parameter) will be set to a random number
 *    between 0 and 1023 inclusive.
 * Refer to the official documentation for more information on this
 * mechanism and other extension introduced by the PH7 engine.
 */
struct ph7_vm_func_arg
{
	SyString sName;      /* Argument name */
	SySet aByteCode;     /* Compiled default value associated with this argument */
	sxu32 nType;         /* Type of this argument [i.e: array, int, string, float, object, etc.] */
	SyString sClass;     /* Class name if the argument expect a class instance [i.e: function foo(BaseClass $bar){} ] */
	sxi32 iFlags;        /* Configuration flags */
	SySet aUnionAlts;    /* Union type alternatives (ph7_type_alt). Empty unless VM_FUNC_ARG_UNION is set. */
	SyString sTypeName;  /* Original type text for error messages, normalized in canonical PHP order */
	sxi32 iPromoteVis;   /* PH7_CLASS_PROT_* when VM_FUNC_ARG_PROMOTED is set */
	sxu32 nLine;         /* The line php's RECV for this parameter carries -- its TYPE's
	                      * first token, else its `$name` (modifiers and attributes do not
	                      * count). An argument refused against it is reported THERE, not
	                      * at the call. 0 = not compiled from source (native, synthesized). */
	SySet aAttrs;        /* Declared #[...] attributes (ph7_attribute records) */
	SyToken *pHooks;     /* Compile time only: a promoted parameter's hook list '{' in the
	                      * class body's token stream, which the class compiler hands to the
	                      * property it mints. 0 = no hook list. */
	SyToken *pFirstTok;  /* Compile time only: the parameter's first token, the key of a doc
	                      * comment written before it -- php's promoted property takes that
	                      * doc comment (GenStateDocAt). */
};
/*
 * One alternative within a union type declaration. Used by parameters,
 * return types, and properties when the declaration is `T1|T2|...`,
 * `A&B` (intersection), or `(A&B)|C` (DNF).
 */
typedef struct ph7_type_alt ph7_type_alt;
struct ph7_type_alt
{
	sxu32 nType;     /* MEMOBJ_* bitmask, or SXU32_HIGH for a class/interface alternative */
	SyString sClass; /* Class/interface name when nType == SXU32_HIGH */
	sxu32 nGroup;    /* Intersection-group id: atoms sharing a group are ANDed (A&B),
	                  * distinct groups are ORed. A pure union is one atom per group. */
};
/* Maximum alternatives in one type declaration; bounds the on-stack atom array
 * in the parser and the per-group tally in the enforcer. Larger than any real
 * union/DNF type. */
#define PHL_UNION_MAX_ALTS 32
/*
 * Each static variable is parsed out and remembered in an instance
 * of the following structure.
 * Note that as an extension, PH7 allow static variable have
 * any complex default value associated with them unlike the standard
 * PHP engine.
 * Example:
 *   static $rand_str = 'PH7'.rand_str(3); // Concatenate 'PH7' with
 *                                         // a random three characters(English alphabet)
 *   var_dump($rand_str);
 *   //You should see something like this
 *   string(6 'PH7awt');
 */
struct ph7_vm_func_static_var
{
	SyString sName;   /* Static variable name */
	SySet aByteCode;  /* Compiled initialization expression  */
	sxu32 nIdx;       /* Object index in the global memory object container */
};
/*
 * Each imported variable from the outside closure environnment is recoded
 * in an instance of the following structure.
 */
struct ph7_vm_func_closure_env
{
	SyString sName;   /* Imported variable name */
	int iFlags;       /* Control flags */
	sxu32 nLine;      /* Source line of this `use ($x)` capture (0 = unknown/implicit):
					   * php reports an undefined by-value capture's E_WARNING at the
					   * variable's own line, which can differ from the closure keyword's
					   * line when the `use` clause wraps. Set only for explicit captures. */
	ph7_value sValue; /* Imported variable value */
	sxu32 nIdx;       /* Reference to the bounded variable if passed by reference
					   *[Example:
					   *  $x = 1;
					   *  $closure = function() use (&$x) { ++$x; }
					   *  $closure();
					   *]
					   */
};
/* Function configuration flags */
#define VM_FUNC_ARG_BY_REF   0x001 /* Argument passed by reference */
#define VM_FUNC_ARG_HAS_DEF  0x002 /* Argument has default value associated with it */
#define VM_FUNC_REF_RETURN   0x004 /* Return by reference */
#define VM_FUNC_CLASS_METHOD 0x008 /* VM function is in fact a class method */
#define VM_FUNC_CLOSURE      0x010 /* VM function is a closure */
#define VM_FUNC_ARG_IGNORE   0x020 /* Do not install argument in the current frame */
#define VM_FUNC_GENERATOR    0x040 /* VM function is a generator (contains yield) */
#define VM_FUNC_ARG_VARIADIC 0x080 /* Argument is variadic (...$args) */
#define VM_FUNC_ARG_NULLABLE 0x100 /* Argument type is nullable (?type or T|null) */
#define VM_FUNC_ARG_UNION    0x200 /* Argument has a union type (use aUnionAlts) */
#define VM_FUNC_ARG_PROMOTED 0x400 /* Constructor promoted property (iPromoteVis holds visibility) */
#define VM_FUNC_ARG_READONLY 0x800 /* Promoted property is readonly (PHP 8.1) */
#define VM_FUNC_RETURN_NULLABLE 0x1000 /* Return type is nullable (?T, T|null, A|B|null) — func-level */
#define VM_FUNC_INTERNAL     0x2000 /* Function was defined while compiling a builtin chunk
                                     * (embedded PHP library). Reflection reports it as internal:
                                     * isInternal() true, getFileName() false. */
#define VM_FUNC_STATIC_CL    0x4000 /* Static closure/arrow fn (`static function () {}` /
                                     * `static fn () =>`): no $this auto-capture, bind refused. */
#define VM_FUNC_ARG_PRIV_SET 0x8000  /* Promoted property is private(set) (PHP 8.4) */
#define VM_FUNC_ARG_PROT_SET 0x10000 /* Promoted property is protected(set) (PHP 8.4) */
#define VM_FUNC_BOUND        0x40000 /* Bound by an UNCONDITIONAL top-level declaration; a second such
                                      * binding of the same name fatals ("Cannot redeclare function ..."),
                                      * matching PHP. Conditional declarations are not marked. */
#define VM_FUNC_ARROW        0x80000 /* Arrow function (`fn()=>expr`): its aClosureEnv captures are ALL
                                      * implicit (auto-scanned from the body), never an explicit `use`
                                      * clause. php does not warn about an undefined auto-capture at
                                      * closure creation — the read fires the warning inside the body —
                                      * so the OP_LOAD_CLOSURE undefined-capture warning is suppressed. */
#define VM_FUNC_NATIVE       0x100000 /* The body is a C routine, not bytecode: ph7_vm_func::pNative
                                       * holds it and aByteCode stays EMPTY. OP_CALL branches to the
                                       * host-function path (no frame, no call record, no operand
                                       * stack) while every step BEFORE the branch — the sVmName
                                       * lookup, $this/self resolution, visibility — runs unchanged,
                                       * so a native method inherits, overrides and dispatches like
                                       * any other. This is what lets a builtin class own its C code
                                       * as a METHOD instead of a global `__prefix_verb` thunk. */
#define VM_FUNC_NATIVE_STATIC 0x200000 /* A VM_FUNC_NATIVE method declared static. Staticness is
                                       * otherwise recorded only on ph7_class_method::iFlags, which
                                       * the OP_CALL dispatcher does not hold — and it must know,
                                       * because the method path falls back to the CALLER's $this
                                       * when the target slot carries a class name rather than an
                                       * object. For a bytecode method that fallback is harmless;
                                       * for a native one it would hand the body a receiver on a
                                       * `C::m()` call and shift how it reads its arguments. Set by
                                       * the native builder only: the compiler's behaviour for
                                       * bytecode methods is deliberately left untouched. */
#define VM_FUNC_NODISCARD 0x400000 /* php 8.5's #[\NoDiscard]: a caller that DROPS this
                                       * function's answer is warned at the call site. Set by
                                       * the compiler from the declared attribute, and by the
                                       * native builder for the internal members php marks
                                       * (PH7_VmFuncSetNoDiscard). The message, when there is
                                       * one, comes from zNoDiscard for a native member and
                                       * from the attribute's own argument for a compiled one. */
#define VM_FUNC_ARG_FINAL 0x800000 /* PHP 8.4's `final` on a PROMOTED property. Kept apart from
                                    * the class-body rule it mirrors: php refuses
                                    * `final private $p` in a class body and ACCEPTS the same
                                    * pair here (modifiers 36), so the screen cannot be shared. */
#define VM_FUNC_USES_THIS 0x1000000 /* php's ZEND_ACC_USES_THIS: the body names `$this` literally
                                    * (a nested closure's or arrow fn's body counts for that one,
                                    * not this; `$$n` and eval() never count). Set by
                                    * PH7_CompileVariable. What it decides: a closure that uses its
                                    * `$this` refuses to be unbound, one that does not drops it. */
#define VM_FUNC_ARG_PUB_SET 0x2000000 /* Promoted property is public(set) (PHP 8.4) */
#define VM_FUNC_METHOD_STATIC 0x4000000 /* A method declared `static`: a call through an object
                                         * binds no `$this` in its frame */
/* next free bit: 0x8000000 */
/*
 * Each user defined function is parsed out and stored in an instance
 * of the following structure.
 * PH7 introduced some powerfull extensions to the PHP 5 programming
 * language like function overloading, type hinting, complex default
 * arguments values and many more.
 * Please refer to the official documentation for more information.
 */
typedef struct VmCvSrc VmCvSrc;
struct VmCvSrc
{
	SyString sName;      /* the variable name, without its `$` (VM-lifetime bytes) */
	sxu32 nLine;         /* the line it first appears on */
};
struct ph7_vm_func
{
	SySet aArgs;         /* Expected arguments (ph7_vm_func_arg instance) */
	SySet aStatic;       /* Static variable (ph7_vm_func_static_var instance) */
	SyString sName;      /* Function name */
	SySet aByteCode;     /* Compiled function body */
	SySet aClosureEnv;   /* Closure environment (ph7_vm_func_closure_env instace) */
	sxi32 iFlags;        /* VM function configuration */
	sxu32 nReturnType;   /* Return type hint (MEMOBJ_* constant, MEMOBJ_VOID, or SXU32_HIGH for class) */
	SyString sSignature; /* Function signature used to implement function overloading
						  * (Refer to the official docuemntation for more information
						  *  on this powerfull feature)
						  */
	SyString sReturnClass; /* Class name when nReturnType == SXU32_HIGH */
	SySet aReturnUnion;  /* Return-type union alternatives (ph7_type_alt). Empty unless union return. */
	SyString sReturnTypeName; /* Original return-type text for error messages, in canonical PHP order */
	sxu8 bStrictTypes;   /* 1 if defining file declared strict_types=1 (governs return-value coercion) */
	sxu16 nLocalName;    /* How many of this body's variable names VmNumberLocals gave a
	                      * number to, capped at PH7_VAR_SLOT_MAX. Meaningful only once
	                      * bNumbered is set; 0 with bNumbered set means the body names no
	                      * variable the compiler wrote down. */
	sxu8 bCvOrdered;     /* 1 = aCvOrder is built (possibly empty) */
	sxu8 bNumbered;      /* 1 = VmNumberLocals has walked this body. Lazily, on the first
	                      * activation, exactly like nMaxStack below and for the same
	                      * reason: a body that has not been walked yet just walks, where a
	                      * compile-time pass would have to answer for every path that can
	                      * build one. */
	sxu8 bQueued;        /* VM_FUNC_CLOSURE only: already on the VM's pending-free list */
	SySet *pCvSrc;       /* VmCvSrc: each variable name the PARSER met in this body, in source
	                      * order with its line -- php's compiled-variable order, which the
	                      * bytecode cannot give (`$y = $x = 1` stores $x first). Filled at
	                      * compile time (allocated on the first name), read by VmFuncCvOrder;
	                      * NULL for a body that names none. A pointer, not an embedded set:
	                      * it keeps this struct, and a method's, inside a 512-byte chunk. */
	SyString *aCvOrder;  /* php's compiled-variable ORDER for this body: the parameters, the
	                      * `use` captures, then every other name by first appearance. A
	                      * returning call frees its locals in this order (VmLeaveFrame).
	                      * Built lazily by VmFuncCvOrder; a run-time closure SHARES its
	                      * template's (OP_LOAD_CLOSURE) and never builds its own. */
	sxu32 nCvOrder;
	sxu32 nCvCap;         /* aCvOrder's capacity */
	SySet aAttrs;        /* Declared #[...] attributes (ph7_attribute records) */
	SyString sDoc;       /* Doc-comment immediately preceding the declaration, delimiters
						  * included (duplicated into the VM allocator); nByte == 0 = none,
						  * Reflection getDocComment() then reports false. */
	SyString sFile;      /* Path of the defining file (aliases the VM-lifetime dup in pVm->aFiles).
						  * nByte == 0 when unknown (builtin chunk, eval, direct API compile):
						  * Reflection getFileName() then reports false. */
	sxu32 nLine;         /* Line of the 'function'/'fn' keyword (Reflection getStartLine) */
	sxu32 nEndLine;      /* Line of the closing brace of the body (Reflection getEndLine) */
	SyString sClosureName; /* A closure/arrow function's php-VISIBLE name, php 8.4's
	                      * `{closure:SCOPE:LINE}` (Zend/zend_compile.c, zend_begin_func_decl).
	                      * Built at COMPILE time — the scope part names the ENCLOSING
	                      * function, which only the compiler knows — and duplicated into the
	                      * VM allocator. sName stays the synthesized unique lookup key
	                      * ("[lambda_3]"); this is what __FUNCTION__, a backtrace, Reflection
	                      * and is_callable() report. nByte == 0 for anything but a closure. */
	SyString sClosureScope;/* The class the closure was written inside, for the `C::` php prefixes
	                        * its argument diagnostics with. Empty for a top-level one. */
	void *pUserData;     /* Upper layer private data associated with this instance */
	sxu32 nObjHandle;    /* VM_FUNC_CLOSURE only: the handle of the Closure object whose death
	                      * queued it, given back once the captures it holds are released
	                      * (php frees a closure's captures before the closure). 0: none */
	sxu32 nCapSkipped;   /* VM_FUNC_CLOSURE only: an arrow function's automatic captures
	                      * that were UNDEFINED at creation and so were never bound.
	                      * They are still declared captures, which php's reflection
	                      * export counts in its `Bound Variables [n]` header. */
	sxi32 nRef;          /* VM_FUNC_CLOSURE only: how many things still need this
	                      * per-instantiation copy -- the Closure OBJECTS whose `$__fn`
	                      * names it, plus every activation currently running it. At zero
	                      * it is unregistered from hFunction and freed. Every closure
	                      * expression evaluated used to mint one of these and leave it in
	                      * the function table for the life of the VM: ~3 KB per closure,
	                      * which on a real workload (phpcs) was over half the engine's
	                      * whole memory footprint. */
	sxu32 nMaxStack;     /* Cached operand-stack depth for this body (BYTECODE stage 7):
						  * 0 = not yet computed; otherwise the number of slots to allocate
						  * per call (a tight bound from VmComputeMaxStack, or the whole
						  * instruction count when the body is not statically modelable). */
	void *pLsbClass;     /* For a closure: the late-static-binding class captured at its
	                      * creation site (ph7_class*), so `static::` inside the body
	                      * resolves like php. NULL for a plain function/method. */
	ph7_user_func *pNative; /* VM_FUNC_NATIVE only: the C body. A ph7_user_func rather than a
	                      * bespoke record because that struct ALREADY carries everything the
	                      * host-call path reads — xFunc, pUserData, sName, the min/max arity
	                      * bounds, zSig/zRet and nByRefMask — so the existing OP_CALL foreign
	                      * block, VmInitCallContext, ph7_context_user_data(), ph7_function_name()
	                      * and VmEnforceBuiltinArgTypes all work on it verbatim. It is NOT
	                      * registered in pVm->hHostFunction: it hangs off this method alone and
	                      * is reachable only through the method, never as a global name. */
	ph7_vm_func *pNextName; /* Next VM function with the same name as this one */
	/* An anonymous function's DECLARATION (the template OP_LOAD_CLOSURE names) and
	 * the per-instantiation copies made of it, which share its arguments, bytecode
	 * and attributes by struct copy. A unit compiled again (each eval() of new code,
	 * each include) declares new templates; the ones its own top-level code makes
	 * are given back when the unit ends, once no copy is left (PH7_VmAnonTplUnitEnd). */
	ph7_vm_func *pTemplate; /* A copy: the template it shares parts with, held */
	sxu32 nTplCopies;    /* A template: its live copies */
	void *pDeclChunk;    /* A template: the bytecode container its OP_LOAD_CLOSURE is in */
	sxu32 nDeclUnit;     /* ...and, when that container is a unit's own top-level chunk, the
	                      * unit's serial (ph7_vm.nUnitSerial): only that unit's end releases it.
	                      * 0 for a function body, a catch or finally body, a case or an arm. */
	sxu8 bTplOrphan;     /* A template whose declaring code is gone: freed with its last copy */
};
/* Forward reference */
typedef struct ph7_builtin_constant ph7_builtin_constant;
typedef struct ph7_builtin_func ph7_builtin_func;
/*
 * Each built-in foreign function (C function) is stored in an
 * instance of the following structure.
 * Please refer to the official documentation for more information
 * on how to create/install foreign functions.
 */
struct ph7_builtin_func
{
	const char *zName;        /* Function name [i.e: strlen(), rand(), array_merge(), etc.]*/
	ProchHostFunction xFunc;  /* C routine performing the computation */
};
/*
 * Each built-in foreign constant is stored in an instance
 * of the following structure.
 * Please refer to the official documentation for more information
 * on how to create/install foreign constants.
 */
struct ph7_builtin_constant
{
	const char *zName;     /* Constant name */
	ProcConstant xExpand;  /* C routine responsible of expanding constant value*/
};
/* Forward reference */
typedef struct ph7_class_method ph7_class_method;
typedef struct ph7_class_attr   ph7_class_attr;
/*
 * One subscript asked of a native class through ph7_class::xDim -- php's
 * read_dimension / has_dimension handlers, as one call.
 *
 * The hook answers by writing pResult (left NULL for a miss, which the ISSET
 * mode reads as "not set"), or REFUSES by naming an exception class in
 * zThrowClass and wording it in zThrowMsg. The refusal is carried back rather
 * than raised here because only the opcode knows how to route a throw out of a
 * mid-expression read, and because php's own two modes disagree about it: an
 * out-of-range `$map[-1]` is a ValueError to a READ (and to `??`, which reads)
 * and a plain FALSE to `isset()`.
 */
typedef struct PH7_NativeDimCtx PH7_NativeDimCtx;
#define PH7_NATIVE_DIM_READ  0 /* php's read_dimension: the value, or NULL for a miss */
#define PH7_NATIVE_DIM_ISSET 1 /* php's has_dimension: presence only, and never a refusal */
/*
 * The WRITE side. Two kinds of class arrive here.
 *
 * One answers reads and stores NOTHING, and may only REFUSE: php's
 * write_dimension and unset_dimension for such a container. The engine's own
 * sentence is `Cannot use object of type C as array`, and a class states its
 * own here -- PDORow's three are `Cannot write to PDORow offset`, `Cannot
 * append to PDORow offset` and `Cannot unset PDORow offset`. A refusal is
 * asked with neither pOffset nor pResult (none of php's wordings names the
 * offset, and there is no answer to write): a hook that does not word one of
 * these must return without touching either.
 *
 * The other really STORES: `$x['a'] = '1'` on a SimpleXMLElement writes an
 * attribute, and php's handler is a write_dimension like any other. Those
 * three modes are asked a second way -- with pOffset (0 for the keyless `$o[]`
 * spelling) and with pResult carrying the INCOMING VALUE -- and the hook says
 * it took the write by setting bStored. A hook that leaves bStored at 0 is the
 * first kind and the caller falls back to the refusal above, which is what
 * keeps DOMNodeList and PDORow answering exactly as they did.
 */
#define PH7_NATIVE_DIM_WRITE  2 /* php's write_dimension with a key */
#define PH7_NATIVE_DIM_APPEND 3 /* ...and its keyless `$o[] = v` spelling */
#define PH7_NATIVE_DIM_UNSET  4 /* php's unset_dimension */
/*
 * php's has_dimension asked the way `empty()` asks it -- a non-zero
 * `check_empty`, which its handlers read as the EMPTINESS question rather than
 * the null one. SimpleXMLElement is the one that answers it differently:
 * `empty($x['a'])` on `a="0"` is TRUE, judged on the ATTRIBUTE'S TEXT, where
 * reading the same offset hands back a truthy object. A hook that has no such
 * distinction leaves pResult alone and the caller falls back to reading the
 * value and judging that, which is every other class's answer.
 */
#define PH7_NATIVE_DIM_NOTEMPTY 5
struct PH7_NativeDimCtx
{
	int iMode;               /* PH7_NATIVE_DIM_* */
	ph7_value *pOffset;      /* The subscript. 0 for the keyless `$o[]` spelling. */
	ph7_value *pResult;      /* READ: where the answer goes (the caller inits it NULL).
	                          * ISSET: set to a bool by the hook. */
	const char *zThrowClass; /* Set by the hook to refuse; 0 (the caller's init) means answered */
	char zThrowMsg[160];     /* ...and its message, formatted by the hook */
	int bIsCtx;              /* READ only: asked by `??` / `??=`, php's BP_VAR_IS read --
	                          * a handler refusing the offset's TYPE words it the way
	                          * isset() does ("... in isset or empty") */
	int bWriteCtx;           /* READ only: this fetch is the BASE of a write -- php's
	                          * read_dimension with BP_VAR_W, `$o[]->p = v`, `$o[0]['k'] = v`.
	                          * A handler whose elements are real nodes may CREATE the one
	                          * asked for and answer it; every other handler ignores it. */
	int bStored;             /* WRITE/APPEND/UNSET only: the hook TOOK the write. 0 -- the
	                          * caller's init -- means it did not, and the access takes the
	                          * `Cannot use object of type C as array` refusal (or the hook's
	                          * own wording of it) instead. */
};
/*
 * One property WRITE asked of a native class through ph7_class::xSet -- php's
 * write_property handler.
 *
 * A native class whose properties are php's OWN C struct rather than real slots
 * states this: php converts the incoming value the way its struct field demands
 * and stores THAT, so `$i->y = 1.5` reads back int(1) and `$i->f = 0.1234567`
 * reads back 0.123456 (an int64 count of microseconds, shown divided). The hook
 * rewrites pValue IN PLACE to whatever must land in the slot -- it runs on every
 * write shape (a plain store, a compound assign, ++/--, a list() target, a
 * foreach target), because it hangs off the same store filter the typed-property
 * enforcement does.
 *
 * Refusing works the way the dimension hook's does: name an exception class in
 * zThrowClass and word it in zThrowMsg, and the filter raises it where the store
 * would have landed. A property php only lets a script write by CREATING a
 * deprecated dynamic one (DateInterval's `days`) is refused here, the scope policy.
 */
typedef struct PH7_NativeSetCtx PH7_NativeSetCtx;
struct PH7_NativeSetCtx
{
	const SyString *pName;   /* The property being written */
	ph7_value *pValue;       /* The incoming value; the hook rewrites it in place */
	const char *zThrowClass; /* Set by the hook to refuse; 0 (the caller's init) means stored */
	char zThrowMsg[160];     /* ...and its message, formatted by the hook */
};
/*
 * One PROPERTY access asked of a native class through ph7_class::xProp --
 * php's read_property / has_property / write_property / unset_property
 * handlers, as one call told which is asking.
 *
 * This is the hook for a class whose properties are not storage at all: php's
 * PDORow answers every read from the statement's CURRENT row, so the object
 * holds no slot for any of them, `get_object_vars()` is EMPTY beside a read
 * that works, and a write is a refusal rather than a store. It is asked only
 * where the instance has NO slot of that name, which for such a class is
 * everywhere -- a native class that keeps real slots and only CONVERTS what
 * lands in them wants ph7_class::xSet instead.
 *
 * READ answers by writing pResult (left NULL for a name the class does not
 * know, which is php's own answer -- not an `Undefined property` warning);
 * ISSET and EXISTS answer by setting pResult to a bool. Either may DECLINE by leaving
 * bAnswered at 0, which puts the name back on the ordinary path. WRITE and
 * UNSET exist only to refuse, the way the dimension hook's write modes do.
 *
 * A refusal is carried back in zThrowClass/zThrowMsg rather than raised here,
 * exactly as PH7_NativeDimCtx's is: only the opcode knows how to route a throw
 * out of a mid-expression access.
 */
#define PH7_NATIVE_PROP_READ  0
#define PH7_NATIVE_PROP_ISSET 1
#define PH7_NATIVE_PROP_WRITE 2
#define PH7_NATIVE_PROP_UNSET 3
/*
 * php's has_property asked the way `empty()` asks it -- ZEND_PROPERTY_NOT_EMPTY,
 * a non-zero `check_empty`, which its handlers read as the EMPTINESS question
 * rather than the null one. It is the same handler and a different answer: a
 * PDORow column holding 0 or "" is `isset()` and is not this.
 */
#define PH7_NATIVE_PROP_NOTEMPTY 4
/*
 * php's write_property, asked at the point the VALUE exists.
 *
 * The modes above are asked by the member opcode, which runs BEFORE the store
 * that carries the value -- enough for a class that only ever refuses a write
 * (PDORow), and not enough for one whose handler really stores (ext/dom's
 * `$el->nodeValue = 'x'`). STORE is the second half: pResult carries the
 * incoming value, and the hook writes it or refuses. It is dispatched from the
 * one place every overloaded write funnels through, so a plain store, a
 * compound assign, a `??=` and Reflection's setValue() all reach it.
 */
#define PH7_NATIVE_PROP_STORE  5
/*
 * php's has_property asked the third way -- ZEND_PROPERTY_EXISTS, which is what
 * `property_exists()` passes and nothing else does. A handler may answer it
 * differently from the emptiness question, and ArrayObject's does: a storage key
 * holding 0 EXISTS and is not `empty()`-false, where PDORow's handler makes no
 * distinction and answers both by truth.
 */
#define PH7_NATIVE_PROP_EXISTS 6
/*
 * "Would you take a WRITE of this name?", asked where the value does not exist
 * yet -- the member opcode's write shapes, which have to decide between the
 * handler, a magic `__set` and creating a property before the store runs.
 *
 * Answering (bAnswered) means the write is the handler's and the rails route it
 * to STORE above; declining leaves the name on the ordinary path. It is the one
 * question a handler must answer without seeing a value, so it is about the NAME
 * and the object's state alone: ext/dom answers it from the class's virtual
 * declarations, ArrayObject from its ARRAY_AS_PROPS flag.
 */
#define PH7_NATIVE_PROP_OWNS   7
typedef struct PH7_NativePropCtx PH7_NativePropCtx;
struct PH7_NativePropCtx
{
	int iMode;               /* PH7_NATIVE_PROP_* */
	const SyString *pName;   /* The property being asked about */
	ph7_value *pResult;      /* READ: where the answer goes (the caller inits it NULL).
	                          * ISSET/NOTEMPTY/EXISTS: set to a bool by the hook.
	                          * STORE: the INCOMING value, which the hook stores. */
	int bAnswered;           /* Set by the hook when it OWNS this name; 0 (the caller's
	                          * init) leaves the access to the ordinary path */
	const char *zThrowClass; /* Set by the hook to refuse; 0 (the caller's init) means answered */
	char zThrowMsg[160];     /* ...and its message, formatted by the hook */
	sxi32 iThrowCode;        /* ...and its php $code. A DOM refusal is a DOMException whose
	                          * code a program reads (DOM_NOT_FOUND_ERR & co), so the number
	                          * has to survive the trip out to the site that raises. 0 -- the
	                          * caller's init -- is every other class's answer. */
	int bQuiet;              /* READ only: this fetch is a LOOKUP (`$o->p ?? d`), php's third
	                          * accessor level -- it takes the VALUE and says nothing about a
	                          * name that is not there, where a plain read reports it. */
	int bWriteCtx;           /* READ only: this fetch is the BASE of a write -- `$o->p[0] = 1`,
	                          * `$o->p[] = 1`, a destructuring target -- so php asks
	                          * get_property_ptr_ptr rather than read_property and a handler
	                          * that CAN hand out a real slot should create the name it is
	                          * missing. Set by the member opcode; ignored by a handler with
	                          * no slot to give. */
	sxu32 nSlot;             /* The memobj index the answer LIVES in, for a handler whose
	                          * property is a real element of something the object owns
	                          * (ArrayObject's storage). SXU32_HIGH -- the caller's init --
	                          * means the answer is a value and the access is not an lvalue,
	                          * which is every virtual property's answer. */
};
/*
 * One COMPARISON asked of a native class through ph7_class::xCmp -- php's
 * compare handler.
 *
 * php asks the LEFT operand's handler and takes whatever it answers, so the
 * handler decides for the pair: what the two objects are compared BY (a
 * DateTime is its instant, and neither its zone nor any property), whether the
 * right operand is even a partner it recognizes, and whether the pair is
 * comparable at all. Asked only for `==`/`<`/`<=>` and friends -- `===` is
 * identity in php and never reaches a handler.
 *
 * The answer is an ordering in iResult. php's ZEND_UNCOMPARABLE is the value 1,
 * which the comparator already uses for every unordered pair (a NaN, two arrays
 * neither containing the other): the operator arms ask `<` from the other side
 * rather than reading one side's sign, so 1 from BOTH directions leaves every
 * relational spelling false and `==` false, which is exactly what php answers
 * for an uncomparable pair.
 *
 * A REFUSAL (php throws DateException out of the DateTimeZone handler) is
 * carried back in zThrowClass/zThrowMsg rather than raised here, the way the
 * dimension hook's is: PH7_MemObjCmp runs under `sort()` and `in_array()` as
 * well as under an operator, and none of those has a throw boundary of its own.
 * The comparator records it on the VM (PH7_CmpRefusalRaise) and the sites that
 * CAN route a throw -- the comparison opcodes, the switch arm and the host-call
 * boundary -- raise it.
 */
typedef struct PH7_NativeCmpCtx PH7_NativeCmpCtx;
struct PH7_NativeCmpCtx
{
	ph7_class_instance *pOther; /* The RIGHT operand as an INSTANCE, or 0 when it is a scalar */
	ph7_value *pOtherValue;     /* ...and the scalar itself, for the object-versus-value door
	                             * (php asks the same handler for `$n == 2`). 0 when pOther is set. */
	int bReversed;              /* The instance is the RIGHT operand: the hook owes the
	                             * answer already flipped, EXCEPT for the uncomparable 1,
	                             * which php answers from both directions alike. */
	int bAnswered;              /* Set by the hook when it RECOGNIZED the partner. The scalar
	                             * door falls back to php's cast rule when it did not; the
	                             * instance door keeps its older "always decided" contract. */
	sxi32 iResult;              /* -1 / 0 / 1; 1 is also php's ZEND_UNCOMPARABLE.
	                             * The caller inits it to 1, so a hook that
	                             * recognizes nothing may simply return. */
	const char *zThrowClass;    /* Set by the hook to refuse; 0 (the caller's init) means answered */
	char zThrowMsg[160];        /* ...and its message, formatted by the hook */
};
/*
 * One ARITHMETIC operator asked of a native class through ph7_class::xArith --
 * php's do_operation handler, which is what makes `$a + $b` mean something for
 * an object.
 *
 * php asks the LEFT operand's handler first and the RIGHT one's when the left
 * has none, so the handler sees a pair it may be either half of and decides for
 * both: what the other operand is allowed to be, how it converts, and what the
 * answer is. Declining (leaving bHandled at 0) puts the pair back on the
 * ordinary numeric path, where an object is `Unsupported operand types`.
 *
 * A REFUSAL is carried back rather than raised here, the way the dimension and
 * compare hooks' are: the opcode owns the operand stack and has to settle it
 * before any throw, and the exception CLASS varies -- BcMath\Number answers
 * ValueError for a string that is not a number and DivisionByZeroError for a
 * zero divisor, neither of which is the TypeError the ordinary path raises.
 */
typedef struct PH7_NativeArithCtx PH7_NativeArithCtx;
struct PH7_NativeArithCtx
{
	const char *zOp;         /* "+", "-", "*", "/", "%" or "**" */
	ph7_value *pLeft;        /* The two operands, in SOURCE order */
	ph7_value *pRight;
	ph7_value *pResult;      /* Where the handler writes the answer */
	int bHandled;            /* Set by the hook to claim the pair */
	const char *zThrowClass; /* ...or set this to refuse; 0 means no refusal */
	char zThrowMsg[160];     /* ...and word it here */
};
/*
 * Each class is parsed out and stored in an instance of the following structure.
 * PH7 introduced powerfull extensions to the PHP 5 OO subsystems.
 * Please refer to the official documentation for more information.
 */
struct ph7_class
{
	ph7_class *pBase;     /* Base class if any */
	char *zDeclFatal;     /* A link-time refusal php raises only where the declaration
	                       * RUNS (a class it does not early-bind): the sentence, raised
	                       * by PH7_VmDeclareHiddenClass. NULL when there is none. */
	sxu32 nDeclFatalLine; /* ...and the line php names for it */
	sxu8 bDeclFatalUnknown; /* ...and that php words it "in Unknown on line 0" */
	sxu8 iNativeIter;     /* 0 not asked yet, 1 php iterates it with its own C iterator
	                       * (no Iterator-method frames), 2 through its methods
	                       * (PH7_VmCallIteratorMethod) */
	struct ph7_decl_diag *pDeclDiag; /* The link-time DEPRECATIONS of a class php links where
	                       * its declaration RUNS (a non-early-bound top-level class, an
	                       * anonymous one), in the order its link raised them. Said there,
	                       * through the runtime error path, by PH7_VmFlushDeclDiag. */
	SyHash hDerived;      /* Derived [child] classes */
	SyString sName;       /* Class full qualified name */
	SyString sDisp;       /* The name a MESSAGE shows, aliasing sName's buffer. The two differ
	                       * for an anonymous class alone: php names one
	                       * `<parent-or-interface-or-"class">@anonymous` + a NUL byte +
	                       * `file:line$hex`, and gets the short form everywhere for free
	                       * because every diagnostic prints a class name with `%s`, which
	                       * stops at the NUL. PHL prints names with the length-counted `%z`,
	                       * so the truncation has to be a field: `sName` is the identity (the
	                       * hash key, and what get_class()/::class/Reflection::getName() hand
	                       * back), `sDisp` is what var_dump, print_r, get_debug_type and every
	                       * diagnostic show. For every other class they are the same bytes and
	                       * the same length. */
	sxi32 iFlags;         /* Class configuration flags [i.e: final, interface, abstract, etc.]  */
	sxu64 nShadowName;    /* One bit per PLAIN name this class holds a MANGLED slot for
	                       * (OoShadowNameBit). PH7_CLASS_SHADOW_PROP says the class has at
	                       * least one; this says WHICH, cheaply enough to ask on every
	                       * property access. Zero when the flag is clear. */
	sxu64 nPrivName;      /* ...and one bit per plain name this class declares as a PRIVATE
	                       * instance property of its own (its trait-composed ones included).
	                       * The other half of the same screen: a scope can only mean a
	                       * mangled slot for a name it declares private itself. */
	SyHash hAttr;         /* Class PROPERTIES [static + instance]. Constants live in hConst */
	SyHash hConst;        /* Class CONSTANTS [incl. enum cases] — php keeps constants and
	                       * properties in SEPARATE namespaces, so `const C` and `public $C`
	                       * coexist. Keyed by name, disjoint from hAttr. */
	SyHash hMethod;       /* Class methods */
	ph7_class_method *pNativeDtor; /* A native class's teardown that php runs as a destructor
	                       * HANDLER, not a method: kept out of hMethod so get_class_methods(),
	                       * method_exists(), Reflection and a call never see it, and found by
	                       * PH7_ClassInstanceCallDestructor when no __destruct is (Generator,
	                       * Fiber: their teardown runs user code, a finally, at the time a
	                       * destructor does -- the shutdown pass included -- which a
	                       * release hook would not). */
	sxu32 nLine;          /* Line number on which this class was declared */
	SySet aInterface;     /* Implemented interface container */
	SySet aTrait;         /* Used trait container */
	ph7_class *pNextName; /* Next class [interface, abstract, etc.] with the same name */
	int bMounted;         /* TRUE if class has been mounted (internal VM state) */
	SyString sFile;       /* Path of the defining file (aliases the VM-lifetime dup in pVm->aFiles).
	                       * nByte == 0 when unknown: Reflection getFileName() reports false. */
	sxu32 nEndLine;       /* Line of the class body's closing brace (Reflection getEndLine) */
	SyString sDoc;        /* Doc-comment preceding the declaration (duplicated; empty = none) */
	SySet aAttrs;         /* Declared #[...] attributes (ph7_attribute records) */
	sxu32 nEnumBacking;   /* Enum backing type: 0 = pure/not an enum, MEMOBJ_INT or MEMOBJ_STRING */
	SySet aDefCache;      /* sxu32 per hAttr position: 1 + the aMemObj slot holding that instance
	                       * property's RESOLVED default, 0 while unresolved. php resolves a
	                       * class's defaults once (zend_update_class_constants) and copies
	                       * them into every later instance, so a default's diagnostics and
	                       * its ini-dependent result belong to the first `new` alone. */
	int bDefsResolved;    /* Every instance default of this class (its base's included) sits in
	                       * aDefCache: the class's resolution evaluated the whole table. */
	SySet aEnumCases;     /* Enum cases (ph7_class_attr *) in declaration order. Case singletons
	                       * materialize lazily and INDIVIDUALLY on first access (php 8.1: a broken
	                       * sibling case does not poison a valid one); an unmaterialized case has
	                       * nIdx == SXU32_HIGH. */
	sxi32 (*xGate)(ph7_context *,ph7_class_instance *,const SyString *,int,ph7_value **);
	                      /* Run before every native METHOD body of this class or a subclass, with
	                       * the receiver and the method's name: php's per-family "is this object
	                       * initialized?" check (GET_REFLECTION_OBJECT, DOM_GET_OBJ...), which an
	                       * object built without its constructor fails. Answers PH7_OK to let the
	                       * body run, or the throw's code to stand in for it. Resolved through the
	                       * ancestors, like xNew; installed by PH7_NativeClassInstallGateHook. */
	void (*xNew)(ph7_vm *,ph7_class_instance *); /* php's create_object handler, run once the
	                       * instance frame exists and before any constructor. A native class whose
	                       * php counterpart answers its declared properties through a READ handler
	                       * uses it to SEED those slots: php's ZipArchive declares `public int
	                       * $numFiles;` with no default and still shows 0 on a fresh object, because
	                       * the handler answers rather than the slot. Seeding is the same fact from
	                       * the other side and keeps Reflection honest -- hasDefaultValue() stays
	                       * false, because there is no default, only a starting value. Resolved
	                       * through the ANCESTORS exactly as xRelease is. */
	void (*xRelease)(ph7_vm *,ph7_class_instance *); /* Native teardown for an instance of this class,
	                       * run by PH7_ClassInstanceRelease while the instance's slots are still
	                       * readable. This is NOT __destruct: php's WeakReference declares no
	                       * destructor, so a native class that must release a C-side resource
	                       * states it here instead of growing a method Reflection would report. */
	const PH7_NativeIterVtab *pIterVtab; /* How an InternalIterator walks an instance of this class
	                       * (php's get_iterator handler). Set on native IteratorAggregates whose
	                       * getIterator() answers PH7_NativeIteratorNew(), and on a native
	                       * ITERATOR whose foreach walks a cursor of its own (SplDoublyLinkedList:
	                       * OP_FOREACH_INIT makes one while no iterator method is overridden);
	                       * 0 everywhere else. */
	sxi32 (*xPresent)(ph7_vm *,ph7_class_instance *,ph7_value *,int); /* php's get_properties /
	                       * get_debug_info handlers, as one callback told which is asking:
	                       * the SHAPE a class SHOWS, which for several native classes is nothing
	                       * like the engine state it keeps. php presents a DateTime as
	                       * date/timezone_type/timezone and a WeakReference as ["object"], while
	                       * the slots underneath are a timestamp and a C-side cell — those slots
	                       * carry PH7_MOD_HIDDEN, and this fills an ARRAY with what php shows.
	                       * The last argument is 1 for the DEBUG surfaces (var_dump/print_r) and 0
	                       * for the property ones (var_export, the (array) cast), because php's
	                       * two handlers do not agree: a WeakReference shows ["object"] to
	                       * var_dump and NOTHING to (array), while a DateTime shows the same three
	                       * keys to both. Never consulted by get_object_vars()/foreach, which php
	                       * answers from the real (scoped) properties, nor yet by serialize(),
	                       * where php's answer is an __serialize/__unserialize pair. */
	sxu8 bLazyUndeclared;         /* the class's LAZY properties (PH7_CLASS_ATTR_NATIVE_LAZY without
	                               * _DEFAULT) are no declaration of php's: its constructor writes
	                               * them into the object's table as it would dynamic ones
	                               * (DateInterval), see PH7_ATTR_UNDECLARED_LAZY */
	const char *zNewRefusalClass; /* ...and the exception CLASS that refusal is, when it is
	                       * not the usual `Error`: php's PDORow refuses `new` with a
	                       * PDOException. 0 selects Error. */
	const char *zNewRefusal; /* php's create_object refusal TEXT for a PH7_CLASS_NOINSTANTIATE
	                       * class, when it is not the usual "Instantiation of class %s is not
	                       * allowed". php words Directory's as "Cannot directly construct
	                       * Directory, use dir() instead"; 0 selects the standard sentence. */
	void (*xClone)(ph7_vm *,ph7_class_instance *,ph7_class_instance *); /* php's clone_obj handler
	                       * analogue: what `clone $o` DOES for an instance beyond the slot-by-slot
	                       * copy, run on (clone, source) after the copy and before any __clone().
	                       * A DOM node's copy must be a copy of the NODE, not a second object over
	                       * the same one -- without this, a mutation through either object writes
	                       * the other. This is NOT __clone: php declares no such method on these
	                       * classes, so Reflection must not report one. Inherited by user
	                       * subclasses (the nearest ancestor's hook runs), which is php's handler
	                       * inheritance. 0 everywhere else. PH7_NativeClassSpec has no field for
	                       * it (a 14th field would touch every row of every spec table under
	                       * -Werror=missing-field-initializers); the owning installer assigns it
	                       * on the mounted class right after PH7_InstallNativeClasses. */
	const char *(*xCloneRefuse)(ph7_class_instance *,const char **); /* the same handler
	                       * REFUSING one instance before any copy is made: answers the message
	                       * and sets the exception class, or answers 0. php's HashContext
	                       * refuses a finalized context ("Cannot clone a finalized HashContext",
	                       * a ValueError) while a live one clones. Consulted up the base chain
	                       * like xClone, by `clone` and by clone(). 0 everywhere else. */
	void (*xDim)(ph7_vm *,ph7_class_instance *,PH7_NativeDimCtx *); /* php's read_dimension /
	                       * has_dimension handlers, as one callback told which is asking.
	                       * A class states this when `$o[$k]` MEANS something and the class
	                       * does not implement ArrayAccess -- php 8.3 gave DOMNodeList and
	                       * DOMNamedNodeMap dimension handlers WITHOUT declaring the
	                       * interface, so `$list[0]` reads there while
	                       * `$list instanceof ArrayAccess` is false. No spec field can say
	                       * that: the interface list is what a class DECLARES, and this is a
	                       * handler underneath it. Assigned on the mounted class by the
	                       * owning installer, like xClone, and inherited by user subclasses
	                       * (the nearest ancestor's hook runs) -- php's handler inheritance,
	                       * which is why a subclass's own offsetGet is NOT consulted for a
	                       * read even when it declares ArrayAccess. The WRITE half stays
	                       * php's: a store, an append and an unset are all
	                       * `Cannot use object of type C as array` unless the class really
	                       * implements ArrayAccess. 0 everywhere else. */
	void (*xSet)(ph7_vm *,ph7_class_instance *,PH7_NativeSetCtx *); /* php's write_property
	                       * handler: what a WRITE to one of this class's declared properties
	                       * converts to (or refuses), for a class whose properties are php's
	                       * own C struct. Reached from the store filter through the slot
	                       * table, so every write shape goes through it. Assigned on the
	                       * mounted class by the owning installer, like xClone and xDim,
	                       * which also flags the class's properties PH7_CLASS_ATTR_NATIVE_SET
	                       * so their slots get registered; inherited by user subclasses the
	                       * way php inherits a handler. 0 everywhere else. */
	void (*xProp)(ph7_vm *,ph7_class_instance *,PH7_NativePropCtx *); /* php's
	                       * read_property / has_property / write_property /
	                       * unset_property handlers, as one callback told which is
	                       * asking; see PH7_NativePropCtx. Consulted only where the
	                       * instance has no slot of that name. Assigned on the mounted
	                       * class by the owning installer, like xClone/xDim/xSet, and
	                       * inherited by user subclasses -- php's handler inheritance.
	                       * 0 everywhere else. */
	int (*xBool)(ph7_vm *,ph7_class_instance *); /* php's cast_object for _IS_BOOL: an
	                       * object is ALWAYS truthy unless its class says otherwise, and
	                       * BcMath\Number is the one that does -- a zero Number is falsy. */
	void (*xArith)(ph7_vm *,ph7_class_instance *,PH7_NativeArithCtx *); /* php's do_operation
	                       * handler; see PH7_NativeArithCtx. 0 for every class that has none,
	                       * which is all of them but BcMath\Number. */
	void (*xCmp)(ph7_vm *,ph7_class_instance *,PH7_NativeCmpCtx *); /* php's compare handler:
	                       * what `==`, `<` and `<=>` MEAN for an instance of this class,
	                       * asked instead of the property-by-property walk. php gives one
	                       * to the three date classes whose state is not their properties --
	                       * a DateTime compares as an INSTANT across DateTime and
	                       * DateTimeImmutable alike, two DateIntervals are never comparable,
	                       * two DateTimeZones of different kinds are a refusal. Asked of the
	                       * LEFT operand only, before the same-class screen and after the
	                       * identity shortcut, and never for `===`. Assigned on the mounted
	                       * class by the owning installer, like xClone/xDim/xSet, and
	                       * inherited by user subclasses (php's handler inheritance: a
	                       * subclass of DateTime still compares as an instant, extra
	                       * properties and all). 0 everywhere else. */
};
/* Class configuration flags */
#define PH7_CLASS_FINAL       0x001 /* Class is final [cannot be extended] */
#define PH7_CLASS_INTERFACE   0x002 /* Class is interface */
#define PH7_CLASS_ABSTRACT    0x004 /* Class is abstract */
#define PH7_CLASS_TRAIT       0x008 /* Class is a trait */
#define PH7_CLASS_TRAIT_VISITING 0x010 /* Trait is currently being applied (cycle detection) */
#define PH7_CLASS_READONLY    0x020 /* Class is readonly (PHP 8.2): every declared property is readonly */
#define PH7_CLASS_INTERNAL    0x040 /* Class was defined while compiling a builtin chunk (embedded PHP
                                     * library). Reflection reports it as internal: isInternal() true,
                                     * getFileName() false. */
#define PH7_CLASS_ENUM        0x080 /* Class is an enum (PHP 8.1). Also carries PH7_CLASS_FINAL. */
#define PH7_CLASS_STATIC_DEFER 0x200 /* This class's static table is not fully materialized: at least
                                      * one static property's default THREW when it was evaluated at
                                      * mount (PH7_CLASS_ATTR_STATIC_DEFER on the attribute) or failed
                                      * its type check (VM_CLASS_ATTR_TYPE_DEFER on the slot), or a
                                      * typed INSTANCE default has yet to be held to its type (php's
                                      * class resolution, which every reader shares). A hint
                                      * only: the access/instantiation sites call
                                      * PH7_VmMaterializeClassStatics, which re-scans the whole base
                                      * chain. Set on the class whose mount saw the failure; the gate
                                      * (VmClassStaticDeferPending) walks the bases, so mount ORDER
                                      * between a base and its subclass does not matter. */
#define PH7_CLASS_LINT_UNBOUND 0x400000 /* Syntax-check compile (phl -l) only: a parent, interface or
                                        * trait this declaration names could not be resolved, and the
                                        * mode carried on with the body rather than refusing. Every
                                        * check that needs the missing member's contents -- #[\Override],
                                        * the unimplemented-abstract count -- is then skipped, which is
                                        * what php does: it reports those only for a class it could
                                        * EARLY-BIND, and it binds nothing whose base it cannot see. */
#define PH7_CLASS_CMP_STORAGE 0x2000000 /* php's compare handler for this class (and its subclasses)
                                     * compares the STORAGE php keeps outside the property table
                                     * -- ArrayObject's array, SplObjectStorage's map -- so `==`
                                     * walks this class's hidden engine slots too. Every other
                                     * class compares its presented properties only, as
                                     * zend_std_compare_objects does. */
#define PH7_CLASS_LATEBIND    0x1000000 /* Not early-bound: php declares this top-level class where its
                                     * statement RUNS (PH7_OP_CLASS_DECLARE). Set by the compile that
                                     * links it, so a subclass in the same file is not early-bound either. */
#define PH7_CLASS_HIDDEN      0x800000 /* ...and its unit has finished compiling while that statement has not
                                     * run: it keeps its hClass slot, but no lookup by name finds it
                                     * (PH7_VmClassEntry). Both flags clear when it is declared. */
#define PH7_CLASS_EARLY_BOUND 0x10000000 /* php binds this declaration while the file COMPILES (top level,
                                         * unconditional, no interface/trait/enum/__toString, a parent
                                         * itself early-bound or internal): a call naming it is known
                                         * then (GenStateCallArgKnownMode) */
#define PH7_CLASS_TOPLEVEL    0x200000 /* Declared UNCONDITIONALLY at file top level. php runs such a
                                     * declaration whatever else is in the file, so two of them under one
                                     * name is a redeclaration even when neither was early-bound -- which
                                     * is the difference between this flag and PH7_CLASS_BOUND below. */
#define PH7_CLASS_BOUND       0x100 /* Bound by an UNCONDITIONAL top-level declaration. PHP fatals on a
                                     * second such binding of the same name ("Cannot redeclare ..."); a
                                     * conditional (if/loop/func-nested) declaration is NOT marked, so the
                                     * `if(false){class C{}}` / `if(!class_exists){..}` guard idioms hoist. */
#define PH7_CLASS_NOCLONE     0x400 /* `clone $o` is a catchable Error for this class. A native class whose
                                     * instances own a C-side resource keyed by a private slot cannot be
                                     * copied slot-by-slot (WeakReference's shared cell would be dropped
                                     * twice), which is exactly why php makes those classes uncloneable.
                                     * Enum cases carry the same rule through PH7_CLASS_ENUM. It is
                                     * php's missing clone_obj handler, so isCloneable() reads it too
                                     * (Generator, Fiber, InternalIterator, Random\Randomizer). */
#define PH7_CLASS_NOSERIALIZE 0x800 /* serialize() of an instance is a catchable Exception naming the
                                     * class, php's answer for every class holding engine state.
                                     * Without it the default object path emits the private slots —
                                     * for these classes a raw POINTER, which unserialize() would
                                     * hand straight back to a method. php's ZEND_ACC_NOT_SERIALIZABLE:
                                     * tested FIRST and unconditionally, so a subclass declaring
                                     * __serialize() is refused too (DOMXPath is the case that shows
                                     * it). INHERITED — the serializer walks pBase, because php's flag
                                     * rides down to every user subclass. */
#define PH7_CLASS_NOSERIALIZE_SUBOK 0x2000 /* The SOFT refusal: php's `ce->serialize` deny HANDLER,
                                     * which the serializer consults only AFTER looking for
                                     * __serialize()/__sleep() — so a SUBCLASS that declares either
                                     * one serializes normally, and php says so in the sentence
                                     * ("…is not allowed, unless serialization methods are
                                     * implemented in a subclass"). The DOM node classes are the
                                     * users; __wakeup() alone does NOT rescue them. Inherited the
                                     * same way as the hard flag. */
#define PH7_CLASS_DIM_WRITABLE 0x4000 /* A write through `$obj[k]` LANDS on this class's storage.
                                       * php's split is the read_dimension handler: an internal
                                       * class whose own handler hands back the real element
                                       * (ArrayObject, ArrayIterator, WeakMap) supports indirect
                                       * modification, while everything routed through
                                       * zend_std_read_dimension — every userland ArrayAccess, and
                                       * the SPL classes that keep the standard handler — gets a
                                       * TEMPORARY, so php notices and drops the write. Inherited
                                       * by subclasses (the flag is looked up along pBase), but
                                       * only while the native offsetGet is still the one that
                                       * answers: an override takes the class off the fast handler
                                       * in php too. See PH7_VmDimFetchWritable. */
/*
 * ph7_class::iFlags bit: `(int)` on an instance of this class answers the OBJECT
 * HANDLE, silently, instead of php's `Object of class X could not be converted to
 * int` warning and its 1. php gives exactly two classes that cast_object -- the
 * curl easy and multi handles -- and the reason is stated in its own source: both
 * used to be RESOURCES, whose `(int)` was the resource id, and a program that keyed
 * a table by it had to keep working. Composer's CurlDownloader is that program.
 * `(float)`, `(string)` and every other cast stay php's refusal, and so does the
 * COMPARISON, which is a different handler (see PH7_NativeCmpOpaqueHandle).
 */
#define PH7_CLASS_HANDLE_ID   0x40000
/*
 * ph7_class::iFlags bit: `get_object_vars()` on an instance of this class is
 * answered by the class's ph7_class::xPresent table rather than by its real
 * slots.
 *
 * php's get_properties handler is asked for three PURPOSES, and its native
 * classes mostly disagree between them -- a DateTime shows its three keys to
 * var_dump and to `(array)` and NOTHING to get_object_vars, a DOM node shows a
 * table to var_dump and nothing to either of the others. SimpleXMLElement is
 * the one that answers all three the same way, so the third purpose is a
 * per-class opt-in instead of a fourth argument every handler would have to
 * learn.
 */
#define PH7_CLASS_VARS_PRESENT 0x80000
/*
 * ph7_class::iFlags bit: `(int)`, `(float)` and every numeric COERCION of an
 * instance of this class run through the class's string form, silently, instead
 * of php's `Object of class X could not be converted to int` warning and its 1.
 *
 * php's SimpleXMLElement is the one that does it: `(int)$xml->count` is the
 * number the element CONTAINS, and `$xml->n + 1` adds to it, because its
 * cast_object answers IS_LONG and IS_DOUBLE from the node's text. Its `(bool)`
 * is a different question again (ph7_class::xBool), and `(string)` is the
 * ordinary __toString().
 */
#define PH7_CLASS_NUM_AS_STRING 0x100000
#define PH7_CLASS_ANON        0x20000 /* Declared by `new class {...}`. php has no NAME to put in a
                                    * type text for it while its body compiles, which is why
                                    * `self` inside one may not be part of an intersection
                                    * (see the scope-keyword screen in the type parser). */
#define PH7_CLASS_SHADOW_PROP 0x10000 /* At least one property of this class is filed under php's
                                       * MANGLED storage name -- a base's PRIVATE instance property,
                                       * carried down so the subclass's objects still hold its slot
                                       * (PH7_ClassAttrStorageName). The only way two slots of one
                                       * object can share a plain NAME, which is what the by-name
                                       * presentation surfaces have to de-duplicate. */
#define PH7_CLASS_LAZY_ATTR    0x8000 /* This class declares at least one PH7_CLASS_ATTR_NATIVE_LAZY
                                       * property. The O(1) gate in front of the materialization walk:
                                       * every native class writes its slots through the same setters,
                                       * and only these two classes have anything to install. */
#define PH7_CLASS_RESOLVED     0x4000000 /* php's ZEND_ACC_CONSTANTS_UPDATED: the class has been
                                         * resolved (instantiated, a static touched, its defaults
                                         * asked for -- PH7_VmMaterializeClassStatics). Before
                                         * that, Reflection's export prints an unfolded default as
                                         * its EXPRESSION (`= K`), after it as the value. */
#define PH7_CLASS_CONSTS_DONE  0x8000000 /* Every class constant of this class (its base's included)
                                         * has been evaluated: the first resolution of the class does
                                         * it, as zend_update_class_constants does, and a failure leaves
                                         * the flag clear so the next resolution raises again */
#define PH7_CLASS_ENUM_VALID  0x20000000 /* Every case of this enum has been made and checked
                                         * (backing types, no duplicate value). A failure leaves it
                                         * clear: php re-runs the whole check on every access, so
                                         * the error is raised again each time. */
#define PH7_CLASS_CTOR_STATE  0x40000000 /* A FINAL native class whose state only its constructor
                                         * makes -- php's internal class with its own create_object:
                                         * ReflectionClass::newInstanceWithoutConstructor() refuses
                                         * it, where any other class gets an uninitialized object. */
#define PH7_CLASS_NOINSTANTIATE 0x1000 /* `new C` is refused by the OBJECT-CREATION step, before the
                                     * constructor's visibility is ever consulted — php's
                                     * "Instantiation of class %s is not allowed", which its
                                     * create_object handler raises. The distinction is visible:
                                     * Closure's __construct is PRIVATE (Reflection prints it that
                                     * way), so without this flag `new Closure` reports a visibility
                                     * refusal ("Call to private Closure::__construct() from global
                                     * scope") where php reports the instantiation one. A class that
                                     * merely wants a private ctor does NOT want this bit. */
/* Class attribute/methods/constants protection levels */
#define PH7_CLASS_PROT_PUBLIC     1 /* public */
#define PH7_CLASS_PROT_PROTECTED  2 /* protected */
#define PH7_CLASS_PROT_PRIVATE    3 /* private */
/*
 * each class attribute (variable, constants) is parsed out and stored
 * in an instance of the following structure.
 */
struct ph7_class_attr
{
	SyString sName;      /* Atrribute name */
	SyString sStoreName; /* php's MANGLED storage name for a PRIVATE instance property --
	                      * "\0DeclaringClass\0name" -- materialized the first time this
	                      * attribute is filed in a class that did not declare it. Empty
	                      * (nByte == 0) until then, and for every other attribute, whose
	                      * storage name is sName. See PH7_ClassAttrStorageName. */
	sxi32 iFlags;        /* Attribute configuration [i.e: static, variable, constant, etc.] */
	sxi32 iProtection;   /* Protection level [i.e: public, private, protected] */
	SySet aByteCode;     /* Compiled attribute body */
	sxu32 nIdx;          /* Attribute index */
	sxu32 nLine;         /* Line number on which this attribute was defined */
	sxu32 nType;         /* Declared type: MEMOBJ_* bitmask, SXU32_HIGH for class, 0 = untyped */
	SyString sClass;     /* Class/interface name when nType == SXU32_HIGH */
	SyString sTypeName;  /* Original type text for error messages (e.g. "?int", "Foo", "string|int") */
	SySet aUnionAlts;    /* Union alternatives (ph7_type_alt). Empty unless PH7_CLASS_ATTR_UNION is set. */
	ph7_class *pDeclClass; /* Class that originally declared this attribute */
	SyString sDoc;       /* Doc-comment preceding the declaration (duplicated; empty = none) */
	SySet aAttrs;        /* Declared #[...] attributes (ph7_attribute records) */
	const void *pNativeValue; /* A native class's literal initializer (PH7_NativeConstDef*), or 0.
	                      * A compiled declaration expresses its default as aByteCode evaluated at
	                      * mount; the C builder has no compiler to emit that, so it hands the
	                      * literal here and the mount writes it straight into the reserved slot.
	                      * Mutually exclusive with a non-empty aByteCode. */
};
/* Attribute configuration */
#define PH7_CLASS_ATTR_STATIC       0x001  /* Static attribute */
#define PH7_CLASS_ATTR_CONSTANT     0x002  /* Constant attribute */
#define PH7_CLASS_ATTR_ABSTRACT     0x004  /* Abstract method */
#define PH7_CLASS_ATTR_FINAL        0x008  /* Final method */
#define PH7_CLASS_ATTR_TYPED        0x010  /* Property has an explicit declared type */
#define PH7_CLASS_ATTR_NULLABLE     0x020  /* Type allows null (?type prefix or T|null union) */
#define PH7_CLASS_ATTR_UNION        0x040  /* Property has a union type (use aUnionAlts) */
#define PH7_CLASS_ATTR_READONLY     0x080  /* readonly property (PHP 8.1) */
#define PH7_CLASS_ATTR_DYNAMIC      0x100  /* Runtime-added (dynamic) property: the ph7_class_attr is
                                            * instance-owned (synthesized, not class-declared) and must
                                            * be freed when the instance is released. */
#define PH7_CLASS_ATTR_ENUMCASE     0x200  /* Enum case: a class constant whose value is the lazily
                                            * materialized case singleton (aByteCode holds the BACKING
                                            * value expression for backed enums; empty when pure). */
#define PH7_CLASS_ATTR_EVALING      0x400  /* Transient: this constant's initializer is being evaluated
                                            * (on-demand, VmClassConstEvalOnDemand). Re-entry means a
                                            * self-referencing constant — php's catchable Error. */
#define PH7_CLASS_ATTR_PRIVATE_SET  0x800  /* private(set) asymmetric visibility (PHP 8.4): writes
                                            * only from the DECLARING class scope (subclasses excluded) */
#define PH7_CLASS_ATTR_PROTECTED_SET 0x1000 /* protected(set) asymmetric visibility (PHP 8.4): writes
                                            * from the declaring class or a subclass scope */
#define PH7_CLASS_ATTR_PUBLIC_SET   0x2000 /* explicit public(set): behaviorally the default, kept
                                            * for the weaker-than-set check and reflection output */
#define PH7_CLASS_ATTR_HOOK_GET     0x4000 /* property has a `get` hook (PHP 8.4): reads dispatch
                                            * __phl_hook_get_NAME (guard-bypassed inside hooks) */
#define PH7_CLASS_ATTR_HOOK_SET     0x8000 /* property has a `set` hook (PHP 8.4): plain writes
                                            * dispatch __phl_hook_set_NAME */
#define PH7_CLASS_ATTR_HOOK_VIRTUAL 0x10000 /* PHP 8.4 VIRTUAL hooked property: none of its own
                                            * hook bodies references `$this->NAME`, so php gives it
                                            * no backing store — excluded from the raw object
                                            * surfaces (var_dump/(array)/print_r/serialize/
                                            * get_class_vars and the get-dispatching walks when it
                                            * has no get hook), no default allowed, reads without a
                                            * get hook are php's "is write-only" Error. PHL still
                                            * allocates the (null) backing slot; this flag hides it. */
#define PH7_CLASS_ATTR_NATIVE_SET   0x100000 /* A NATIVE class's property whose WRITES run through
                                            * ph7_class::xSet (php's write_property). Set by the
                                            * installer that assigns the hook, and read by the two
                                            * places that care: instantiation, which registers the
                                            * slot so the store filter can find it, and the filter
                                            * itself. A slot carrying it is registered in
                                            * pVm->hTypedSlot exactly as a typed one is -- that table
                                            * is "slots a store must be filtered through", and the
                                            * two reasons compose (a native property may also be
                                            * typed). */
#define PH7_CLASS_ATTR_REFSRCPIN    0x8000000 /* STATIC property that is the SOURCE of a reference:
                                               * it holds one counted pin on its own slot, the
                                               * instance-side VM_CLASS_ATTR_REFSRCPIN's twin. A
                                               * class static lives as long as the VM, so the pin
                                               * is never given back -- which is the point: it
                                               * stops the other end's unpin from freeing it. */
#define PH7_CLASS_ATTR_REFBOUND     0x80000 /* STATIC property currently bound to another slot by `=&`
                                             * (`C::$s =& $x`). The instance side records this per
                                             * INSTANCE (VM_CLASS_ATTR_REFBOUND); a static has one slot
                                             * per declaration, so the bit lives here. It says the slot
                                             * this attribute points at is held by a COUNTED pin, and a
                                             * rebind must give that pin back rather than free a slot the
                                             * attribute never owned. */
#define PH7_CLASS_ATTR_HIDDEN       0x40000 /* A NATIVE class's engine slot: real storage that php keeps
                                            * in its own C struct and therefore never shows. Excluded
                                            * from every PRESENTATION surface — var_dump/print_r/
                                            * var_export, (array), get_object_vars, foreach, json_encode,
                                            * serialize, http_build_query and Reflection's property
                                            * listing — while `new`, clone and the native bodies' own
                                            * PH7_NativeAttr() reads still see it. Set from
                                            * PH7_MOD_HIDDEN on a PH7_NativePropDef. Use it for a slot
                                            * php shows NOTHING for (a handle, a cursor cache); a slot
                                            * php shows under a DIFFERENT name (ArrayObject's `storage`,
                                            * DateTime's `date`) wants the recorded presentation hook
                                            * still asks for, not this bit. */
#define PH7_CLASS_ATTR_STATIC_DEFER 0x20000 /* STATIC property whose default initializer THREW when it
                                            * was evaluated at class mount. php never evaluates a static
                                            * default at declaration time — it materializes the class's
                                            * static table at the FIRST static-property access — so the
                                            * mount-time throw is raised MUTED (VmEvalDefaultMuted: no
                                            * catch runs, nothing is reported) and rolled back whole,
                                            * and the initializer re-runs at that first access
                                            * (PH7_VmMaterializeClassStatics), where php raises it.
                                            * Cleared once the initializer completes without throwing:
                                            * a class whose bad default is never READ stays silent in
                                            * both engines, and a re-run that now succeeds (the constant
                                            * it names was define()d after the declaration) answers the
                                            * value, as php's does. */
#define PH7_CLASS_ATTR_NATIVE_VIRTUAL 0x200000 /* A NATIVE class's property that php FABRICATES on
                                            * demand (its get_properties handler) instead of keeping
                                            * in the object's real property table. DatePeriod's seven
                                            * are php's case: they read and write like ordinary
                                            * properties, so PHL declares real slots for them, but
                                            * php's COMPARISON walks the real table and finds nothing
                                            * there -- which is why any two DatePeriods are equal in
                                            * php whatever they contain, while a subclass's own
                                            * property still decides. Read only by the object
                                            * comparator; presentation is the HIDDEN bit's business,
                                            * and these are shown. */
#define PH7_CLASS_ATTR_NATIVE_LAZY  0x400000 /* A NATIVE class's property the OBJECT does not hold until
                                            * its constructor fills it. php's DateInterval and
                                            * DatePeriod are the case: the state lives in a C struct the
                                            * constructor allocates, and the property table is written
                                            * FROM that struct -- so an object nobody constructed has
                                            * no such property at all, and `$i->y` there is an
                                            * `Undefined property` warning, `isset()` is false and
                                            * get_object_vars()/foreach see nothing. The instance frame
                                            * skips these at `new`; the whole set is installed, in
                                            * declared order, the first time a C body writes one
                                            * (PH7_NativeMaterializeLazy), which is every constructor
                                            * and every C factory. */
/* A LAZY property php does NOT declare (DateInterval's ten, not PDORow's queryString):
 * the class has no such property, and an object that holds one holds it as php's
 * dynamic properties are held. */
#define PH7_ATTR_UNDECLARED_LAZY(pAttr) \
	( ((pAttr)->iFlags & (PH7_CLASS_ATTR_NATIVE_LAZY|PH7_CLASS_ATTR_NATIVE_LAZY_DEFAULT)) \
	  == PH7_CLASS_ATTR_NATIVE_LAZY && (pAttr)->pDeclClass && (pAttr)->pDeclClass->bLazyUndeclared )
#define PH7_CLASS_ATTR_NATIVE_LAZY_DEFAULT 0x800000 /* A LAZY property php really does DECLARE -- so
                                            * Reflection lists it whatever the object holds -- and whose
                                            * READ, while the slot is still absent, answers the declared
                                            * literal in SILENCE. php's split between its two handlers:
                                            * DatePeriod declares its seven and reads them through a
                                            * read_property that answers the ZEROED struct
                                            * (null/0/false), while DateInterval declares nothing at all
                                            * and its ten are undefined until the constructor runs. The
                                            * literal IS that zeroed field, which is why one bit says
                                            * both things. */
#define PH7_CLASS_ATTR_NATIVE_NOWRITE 0x1000000 /* A NATIVE class's property whose write_property
                                            * handler REFUSES every write. DatePeriod's seven are
                                            * php's case: its handler answers `Cannot modify readonly
                                            * property C::$p` -- the readonly WORDING without the
                                            * readonly flag, so Reflection still reports isReadOnly()
                                            * false -- and its unset handler answers `Cannot unset
                                            * C::$p`. Every write form is refused, not just `=`:
                                            * `++`, a by-reference bind, a destructuring target, and
                                            * a write to an object that was never constructed. */
#define PH7_CLASS_ATTR_NATIVE_ONDEMAND 0x2000000 /* A LAZY property the group materialization
                                            * SKIPS: it is installed only when a C body writes
                                            * it by name, so an object that never took one does
                                            * not carry the name at all. php's DateInterval
                                            * `date_string` is the case -- it exists on an
                                            * interval built from a STRING and on no other, and
                                            * `isset()`/`property_exists()` answer false there. */
#define PH7_CLASS_ATTR_NATIVE_LAZYSLOT 0x20000000 /* A NATIVE class's property php declares as a real
                                            * slot it fills on the FIRST read: the object carries
                                            * the name from `new` in its declared position and
                                            * uninitialized, so every presentation surface leaves
                                            * it out until something reads it, and the read routes
                                            * to the class's own handler rather than raising the
                                            * uninitialized-typed Error. php's `Dom\Element::$children`,
                                            * `$classList` and `Dom\Document::$implementation` are the
                                            * case -- Reflection reports them NOT virtual, and
                                            * `get_object_vars()` answers them only after the read.
                                            * Rides with NATIVE_NOWRITE: the handler owns the write. */
#define PH7_CLASS_ATTR_FABRICATED   0x10000000 /* METHOD php builds on demand instead of keeping in
                                 * the class's function table. See PH7_MOD_FABRICATED for the five
                                 * doors and how each of them answers. */
#define PH7_CLASS_ATTR_NATIVE_NOSLOT 0x4000000 /* A NATIVE class's VIRTUAL property: php DECLARES the
                                            * name (Reflection lists it, property_exists() answers
                                            * true, isVirtual() true and hasDefaultValue() false) and
                                            * keeps NO slot for it -- every value is a read_property /
                                            * write_property handler over the extension's own state.
                                            * ext/dom is the case: all forty of `DOMDocument`'s are
                                            * handlers, which is why php's `(array)` cast,
                                            * `get_object_vars()`, `json_encode()`, `foreach`,
                                            * `var_export()` and `get_mangled_object_vars()` show
                                            * NOTHING for one while `print_r`/`var_dump` show the
                                            * whole forty (the get_debug_info handler, ph7_class::
                                            * xPresent). The instance frame skips these at `new`, so
                                            * a read, a write and an isset() all take the miss path
                                            * and reach the class's __get/__set/__isset exactly as an
                                            * undeclared name does; `unset()` is php's
                                            * `Cannot unset C::$p` rather than a silent no-op. */
/* next free bit: 0x8000000 */
/*
 * Does a store into this property's slot have to be FILTERED? Two unrelated
 * reasons say yes -- a declared TYPE to enforce and a native class's own write
 * handler -- and both are answered by one lookup, since pVm->hTypedSlot keys
 * every filtered slot by its memobj index. Instantiation registers on this
 * predicate and the teardown paths deregister on it, so the two must never
 * disagree.
 */
#define PH7_CLASS_ATTR_TYPE_LAZY   0x40000000 /* A TYPED constant whose initializer php's compiler could not
                                           * fold: its type is judged when it is first READ, a TypeError
                                           * there -- never the declaration-time fatal */
#define PH7_ATTR_STORE_FILTERED(pAttr) \
	(((pAttr)->iFlags & (PH7_CLASS_ATTR_TYPED|PH7_CLASS_ATTR_NATIVE_SET \
	                     |PH7_CLASS_ATTR_NATIVE_NOWRITE)) != 0)
/*
 * Declaring a class from C (oo_native.c).
 *
 * A subsystem describes its classes as static tables and hands them to
 * PH7_InstallNativeClasses(), which drives the very builders the compiler drives
 * for `class Foo {}`. The point of the exercise is the METHOD table: a method's
 * body may be a C routine (VM_FUNC_NATIVE), so the engine-access helpers that had
 * to be global `__prefix_verb()` thunks — because only a global function could be
 * C — become methods of the class they always belonged to.
 */
/* Member modifiers. Visibility defaults to public when none is given. */
#define PH7_MOD_PUBLIC     0x00
#define PH7_MOD_PROTECTED  0x01
#define PH7_MOD_PRIVATE    0x02
#define PH7_MOD_STATIC     0x04
#define PH7_MOD_FINAL      0x08
#define PH7_MOD_ABSTRACT   0x10 /* No body: an interface's method, or an abstract declaration */
#define PH7_MOD_HIDDEN     0x20 /* PROPERTY only: an engine slot php keeps in its own struct and
                                 * never presents (PH7_CLASS_ATTR_HIDDEN). */
#define PH7_MOD_READONLY   0x40 /* PROPERTY only: php's `readonly` (PH7_CLASS_ATTR_READONLY) */
#define PH7_MOD_PROT_SET   0x80 /* PROPERTY only: php's `protected(set)` asymmetric visibility */
#define PH7_MOD_PRIV_SET   0x100 /* PROPERTY only: php's `private(set)` asymmetric visibility */
#define PH7_MOD_ONDEMAND   0x200 /* PROPERTY only: installed on the object only when a C body
                                  * writes it (PH7_CLASS_ATTR_NATIVE_ONDEMAND) */
#define PH7_MOD_VIRTUAL    0x400 /* PROPERTY only: php's VIRTUAL native property -- declared on the
                                  * class and answered by its own handlers, with NO slot on the
                                  * object (PH7_CLASS_ATTR_NATIVE_NOSLOT) */
#define PH7_MOD_LAZYSLOT   0x1000 /* PROPERTY only: php's lazily-filled REAL slot -- declared and
                                  * carried uninitialized from `new`, filled by the class's own
                                  * property handler on the first read
                                  * (PH7_CLASS_ATTR_NATIVE_LAZYSLOT). */
#define PH7_MOD_BODY_ARITY 0x2000 /* METHOD only: the signature DESCRIBES the parameters (Reflection,
                                  * named arguments) but the C body screens the argument COUNT,
                                  * with a refusal of its own: no minimum or maximum is enforced
                                  * before it runs. DatePeriod::__construct's four declared
                                  * parameters and its one three-shape TypeError for every count. */
#define PH7_MOD_FABRICATED 0x800 /* METHOD only: php does not keep this one in the class's function
                                  * table -- it BUILDS it when something asks (Closure::__invoke is
                                  * the whole set). Present to method_exists(), hasMethod(),
                                  * getMethod() and getMethods(); absent from get_class_methods()
                                  * and from the class's own export, and refused by
                                  * ReflectionMethod::__construct, which is exactly the shape those
                                  * five doors have in php (PH7_CLASS_ATTR_FABRICATED). */
/* Literal kinds a native class constant may carry */
#define PH7_NATIVE_VAL_NULL   0
#define PH7_NATIVE_VAL_INT    1
#define PH7_NATIVE_VAL_STRING 2
#define PH7_NATIVE_VAL_BOOL   3
#define PH7_NATIVE_VAL_DOUBLE 4
#define PH7_NATIVE_VAL_ARRAY  6 /* The EMPTY array, php's `private array $trace = [];`. The
                                 * only array literal a stub default needs — anything with
                                 * elements would want the compiler's byte-code. */
#define PH7_NATIVE_VAL_NONE   5 /* On a PROPERTY row only: the slot has NO default at all,
                                 * php's `public string $name;`. It needs a declared zType to
                                 * mean anything (an untyped slot without a default is null),
                                 * and it makes the property UNINITIALIZED at `new` — reading
                                 * it before the class's own C body writes it is php's
                                 * "must not be accessed before initialization" Error, and
                                 * hasDefaultValue() answers false. PH7_NATIVE_VAL_NULL is the
                                 * different thing it reads like: an explicit `= null`. */
typedef struct PH7_NativeMethodDef PH7_NativeMethodDef;
typedef struct PH7_NativeConstDef  PH7_NativeConstDef;
typedef struct PH7_NativeClassSpec PH7_NativeClassSpec;
struct PH7_NativeMethodDef
{
	const char *zName;       /* php-visible method name */
	sxi32 iMods;             /* PH7_MOD_* */
	const char *zSig;        /* PHP-style parameter list ("string $name, int $flags = 0"),
	                          * or 0 for "unenforced". Static storage: never freed. Drives
	                          * arity enforcement, the by-ref mask AND Reflection, from the
	                          * one string — the same contract aBuiltinSig[] has. */
	const char *zRet;        /* Return-type text, or 0 */
	ProchHostFunction xFunc; /* The body */
};
struct PH7_NativeConstDef
{
	const char *zName;
	sxi32 iMods;
	sxi32 iType;             /* PH7_NATIVE_VAL_* */
	ph7_int64 iValue;        /* INT / BOOL */
	const char *zValue;      /* STRING */
	double rValue;           /* DOUBLE */
};
/*
 * A declared property. Its default is the same literal record a constant uses --
 * a compiled declaration would carry compiled byte-code here, which the builder
 * has no compiler to emit, so the value is stated directly and materialized at
 * `new` (instance) or at mount (static) by PH7_NativeLiteralValue.
 */
typedef struct PH7_NativePropDef PH7_NativePropDef;
struct PH7_NativePropDef
{
	const char *zName;
	sxi32 iMods;             /* PH7_MOD_* (STATIC supported; FINAL ignored) */
	PH7_NativeConstDef sDefault; /* iType PH7_NATIVE_VAL_NULL = plain null default,
	                              * PH7_NATIVE_VAL_NONE = no default at all (typed slots) */
	const char *zType;       /* Declared type as php writes it ("?string", "int", "DateInterval"),
	                          * or 0 for an untyped slot. Enforced on every store and printed by
	                          * Reflection exactly as a compiled `public ?string $p` would be —
	                          * php declares a type on every property it presents, so a slot the
	                          * class SHOWS wants one. Single atoms only (a leading `?` plus one
	                          * scalar keyword or class name); a union needs the compiler's
	                          * alternative set and is not expressible here. */
};
struct PH7_NativeClassSpec
{
	const char *zName;
	const char *zParent;     /* or 0 */
	const char *zImplements; /* comma-separated list, or 0 */
	sxi32 iFlags;            /* PH7_CLASS_FINAL / ABSTRACT / INTERFACE / READONLY */
	const PH7_NativeMethodDef *aMethod; sxu32 nMethod;
	const PH7_NativeConstDef  *aConst;  sxu32 nConst;
	const PH7_NativePropDef   *aProp;   sxu32 nProp;
	void (*xRelease)(ph7_vm *,ph7_class_instance *); /* or 0; see ph7_class::xRelease */
	const PH7_NativeIterVtab *pIterVtab; /* or 0; see ph7_class::pIterVtab */
	/* xNew is not stated here: a spec that wants one installs it after mounting
	 * with PH7_NativeClassInstallNewHook(), the way the property, set and
	 * comparison hooks are installed. */
	sxi32 (*xPresent)(ph7_vm *,ph7_class_instance *,ph7_value *,int); /* or 0; see ph7_class::xPresent */
};
/*
 * One `case Name = <literal>;` of a native ENUM. The backing value is the same
 * literal record a constant carries; iType PH7_NATIVE_VAL_NULL is a PURE enum's
 * case, which has no value at all.
 */
typedef struct PH7_NativeEnumCase PH7_NativeEnumCase;
struct PH7_NativeEnumCase
{
	const char *zName;
	PH7_NativeConstDef sValue;   /* the backing literal; zName/iMods unused */
};
PH7_PRIVATE sxi32 PH7_InstallNativeClasses(ph7_vm *pVm,const PH7_NativeClassSpec *aSpec,sxu32 nSpec);
PH7_PRIVATE int PH7_ClassInstancePresent(ph7_class_instance *pThis,ph7_value *pOut,int bDebug);
PH7_PRIVATE int PH7_ClassHasNativeDim(ph7_class *pClass);
PH7_PRIVATE int PH7_ClassNativeDim(ph7_class_instance *pThis,PH7_NativeDimCtx *pCtx);
/* Offer a dimension WRITE / APPEND / UNSET to the class's own handler, with the
 * offset and the incoming value. Answers 1 when the handler TOOK it (or refused
 * it in its own words, which zThrowClass then carries) and 0 when the caller
 * must raise the ordinary refusal. */
PH7_PRIVATE int PH7_ClassNativeDimStore(ph7_class_instance *pThis,int iMode,
	ph7_value *pOffset,ph7_value *pValue,PH7_NativeDimCtx *pCtx);
/* The refusal a native container gives a dimension WRITE/APPEND/UNSET: its own
 * sentence when its hook words one, and php's `Cannot use object of type C as
 * array` for every class that does not. Answers the message length. */
PH7_PRIVATE sxu32 PH7_ClassNativeDimRefusal(ph7_class_instance *pThis,int iMode,
	char *zMsg,sxu32 nMsg);
/* php's instantiation gate -- interface / trait / enum / abstract / a class
 * whose create_object handler refuses -- asked by every C-side `new`. */
PH7_PRIVATE sxi32 PH7_VmCheckInstantiable(ph7_context *pCtx,ph7_class *pClass);
PH7_PRIVATE int PH7_ClassHasNativeProp(ph7_class *pClass);
PH7_PRIVATE int PH7_ClassNativeProp(ph7_class_instance *pThis,PH7_NativePropCtx *pCtx);
PH7_PRIVATE int PH7_ClassNativePropAsk(ph7_class_instance *pThis,PH7_NativePropCtx *pCtx,
	int iMode,const SyString *pName,ph7_value *pResult);
PH7_PRIVATE sxi32 PH7_NativeClassInstallPropHook(ph7_vm *pVm,const char *zClass,
	void (*xProp)(ph7_vm *,ph7_class_instance *,PH7_NativePropCtx *));
PH7_PRIVATE int PH7_ClassNativePropOwns(ph7_class_instance *pThis,const SyString *pName);
PH7_PRIVATE int PH7_ClassNativeSet(ph7_class_instance *pThis,PH7_NativeSetCtx *pCtx);
PH7_PRIVATE sxi32 PH7_NativeClassInstallSetHook(ph7_vm *pVm,const char *zClass,
	void (*xSet)(ph7_vm *,ph7_class_instance *,PH7_NativeSetCtx *));
PH7_PRIVATE sxi32 PH7_NativeClassInstallNewHook(ph7_vm *pVm,const char *zClass,
	void (*xNew)(ph7_vm *,ph7_class_instance *));
PH7_PRIVATE sxi32 PH7_NativeClassInstallGateHook(ph7_vm *pVm,const char *zClass,
	sxi32 (*xGate)(ph7_context *,ph7_class_instance *,const SyString *,int,ph7_value **));
PH7_PRIVATE int PH7_ClassNativeCmp(ph7_class_instance *pLeft,ph7_class_instance *pRight,sxi32 *pResult);
PH7_PRIVATE int PH7_ClassNativeCmpValue(ph7_class_instance *pLeft,ph7_value *pOther,
	int bReversed,sxi32 *pResult);
PH7_PRIVATE void PH7_NativeCmpOpaqueHandle(ph7_vm *pVm,ph7_class_instance *pThis,PH7_NativeCmpCtx *pCtx);
PH7_PRIVATE int PH7_ClassCastsToHandleId(ph7_class *pClass);
PH7_PRIVATE int PH7_ClassNumberIsString(ph7_class *pClass);
PH7_PRIVATE int PH7_ClassVarsFromPresent(ph7_class *pClass);
PH7_PRIVATE sxi32 PH7_NativeClassInstallCmpHook(ph7_vm *pVm,const char *zClass,
	void (*xCmp)(ph7_vm *,ph7_class_instance *,PH7_NativeCmpCtx *));
PH7_PRIVATE sxi32 PH7_NativeClassInstallArithHook(ph7_vm *pVm,const char *zClass,
	void (*xArith)(ph7_vm *,ph7_class_instance *,PH7_NativeArithCtx *));
PH7_PRIVATE sxi32 PH7_NativeClassInstallBoolHook(ph7_vm *pVm,const char *zClass,
	int (*xBool)(ph7_vm *,ph7_class_instance *));
PH7_PRIVATE int PH7_ClassNativeBool(ph7_class_instance *pThis,int *pOut);
/*
 * What VmArithOperandStep() decided about one operator's pair.
 */
#define PH7_ARITH_ORDINARY  0   /* no handler: run the numeric arithmetic */
#define PH7_ARITH_HANDLED   1   /* a handler answered; the destination already holds it */
#define PH7_ARITH_REFUSED  (-1) /* throw *pzClass with the message in pMsgOut */
PH7_PRIVATE int VmArithOperandStep(ph7_vm *pVm,ph7_value *pLeft,ph7_value *pRight,
	const char *zOp,ph7_value *pDest,const char **pzClass,SyBlob *pMsgOut);
PH7_PRIVATE int PH7_ValueHasArithHandler(ph7_value *pVal);
PH7_PRIVATE sxi32 PH7_NativeClassMarkVirtualProps(ph7_vm *pVm,const char *zClass);
PH7_PRIVATE sxi32 PH7_NativeClassMarkLazyProps(ph7_vm *pVm,const char *zClass,int bDefaultRead);
PH7_PRIVATE sxi32 PH7_NativeClassMarkNoWriteProps(ph7_vm *pVm,const char *zClass);
PH7_PRIVATE void PH7_NativeMaterializeLazy(ph7_vm *pVm,ph7_class_instance *pObj);
PH7_PRIVATE void PH7_NativeHideAttr(ph7_class_instance *pObj,const char *zName);
/*
 * The refusal a native compare handler carried back (ph7_vm::zCmpRefusalClass):
 * pending? raise it here, where a throw can be routed; raise it on a host CALL
 * CONTEXT, so a builtin that compared reports it the way its own throws are
 * reported; or drop it, for the two comparison doors that are not PHP execution
 * at all (the public ph7_value_compare, a VM reset).
 */
PH7_PRIVATE int PH7_CmpRefusalPending(ph7_vm *pVm);
/* Record php's comparison-recursion refusal ("Nesting level too deep - recursive
 * dependency?", an Error) through the same channel, for the two walks -- arrays and
 * objects -- that find themselves inside a container they are already inside. */
PH7_PRIVATE void PH7_CmpRefusalNesting(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_CmpRefusalRaise(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_CmpRefusalRaiseCtx(ph7_context *pCtx);
PH7_PRIVATE void PH7_CmpRefusalClear(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_InstallEnumInterfaceMethods(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE sxi32 PH7_InstallNativeEnum(ph7_vm *pVm,const char *zName,sxu32 nBacking,
	const PH7_NativeEnumCase *aCase,sxu32 nCase,
	const PH7_NativeMethodDef *aMethod,sxu32 nMethod);
PH7_PRIVATE sxi32 PH7_NativeClassInstallMethod(ph7_vm *pVm,ph7_class *pClass,
	const PH7_NativeMethodDef *pDef,void *pUserData);
/*
 * Attach one `#[Name(literal, ...)]` to a class declared from C. php puts an
 * attribute on two of its own attribute classes, and the whole record — the FQN
 * plus its arguments — is what the engine reads to VALIDATE a target and what
 * ReflectionAttribute answers.
 */
typedef struct PH7_NativeAttrArg PH7_NativeAttrArg;
struct PH7_NativeAttrArg
{
	const char *zName;           /* named argument, or 0 for a positional one */
	PH7_NativeConstDef sValue;   /* the literal; zName/iMods unused */
};
/* One deprecated internal name (see the typedef above ph7_user_func). */
struct ph7_deprecated_name
{
	const char *zName;  /* php's subject, without the trailing "()" */
	const char *zWhy;   /* what follows "is deprecated since ": "8.2",
	                     * "8.5, use method SplObjectStorage::offsetSet() instead" */
	PH7_NativeAttrArg aArg[2]; /* the same two halves as php's own `#[\Deprecated(since:,
	                     * message:)]` on the declaration, which Reflection reports */
	sxu32 nArg;         /* 1 when php gives no message, else 2 */
};
/* A row states php's two halves once: the notice reads them joined, and
 * Reflection reports them as the `#[\Deprecated]` arguments php declares.
 * The function/method table and the constant table both fill rows this way. */
#define PH7_DEP_ARG(K,V) { K, { 0, 0, PH7_NATIVE_VAL_STRING, 0, V, 0.0 } }
#define PH7_DEP_MSG(N,S,M) { N, S ", " M, { PH7_DEP_ARG("since",S), PH7_DEP_ARG("message",M) }, 2 }
#define PH7_DEP_SINCE(N,S) { N, S, { PH7_DEP_ARG("since",S), { 0, { 0, 0, 0, 0, 0, 0.0 } } }, 1 }
PH7_PRIVATE sxi32 PH7_NativeAttrSetAdd(ph7_vm *pVm,SySet *pAttrs,
	const char *zAttr,const PH7_NativeAttrArg *aArg,sxu32 nArg);
PH7_PRIVATE SySet * PH7_VmDeprecatedAttrs(ph7_vm *pVm,const ph7_deprecated_name *pDep);
PH7_PRIVATE sxi32 PH7_NativeClassAddAttribute(ph7_vm *pVm,ph7_class *pClass,
	const char *zAttr,const PH7_NativeAttrArg *aArg,sxu32 nArg);
PH7_PRIVATE sxi32 PH7_NativeMethodSetNoDiscard(ph7_vm *pVm,ph7_class *pClass,
	const char *zMethod,const PH7_NativeAttrArg *aArg,sxu32 nArg);
PH7_PRIVATE sxi32 PH7_NativeClassInstallProperty(ph7_vm *pVm,ph7_class *pClass,
	const PH7_NativePropDef *pDef);
PH7_PRIVATE void PH7_NativeLiteralValue(ph7_vm *pVm,const void *pLiteral,ph7_value *pOut);
PH7_PRIVATE void PH7_NativeSetProp(ph7_vm *pVm,ph7_class_instance *pObj,
	const char *zProp,sxu32 nProp,ph7_value *pSrcVal);
/*
 * Reading and writing a native instance's own declared slots. Every native class
 * does this constantly (the date family had a private copy of the whole set), so
 * the accessors live with the builder that declares the slots.
 */
PH7_PRIVATE ph7_value * PH7_NativeAttr(ph7_class_instance *pObj,const char *zName);
PH7_PRIVATE int PH7_NativeAttrIsUninit(ph7_class_instance *pObj,const char *zName);
PH7_PRIVATE sxi64 PH7_NativeAttrInt(ph7_class_instance *pObj,const char *zName);
PH7_PRIVATE ph7_class_instance * PH7_NativeAttrObj(ph7_class_instance *pObj,const char *zName);
PH7_PRIVATE int PH7_NativeAttrTruthy(ph7_class_instance *pObj,const char *zName);
PH7_PRIVATE void PH7_NativeAttrStr(ph7_class_instance *pObj,const char *zName,
	const char **pzOut,int *pnOut);
PH7_PRIVATE void PH7_NativeSetAttrInt(ph7_vm *pVm,ph7_class_instance *pObj,const char *zName,sxi64 iVal);
#ifndef PH7_OMIT_FLOATING_POINT
PH7_PRIVATE void PH7_NativeSetAttrReal(ph7_vm *pVm,ph7_class_instance *pObj,const char *zName,ph7_real rVal);
#endif
PH7_PRIVATE void PH7_NativeSetAttrStr(ph7_vm *pVm,ph7_class_instance *pObj,const char *zName,
	const char *zVal,int nVal);
PH7_PRIVATE void PH7_NativeSetAttrBool(ph7_vm *pVm,ph7_class_instance *pObj,const char *zName,int bVal);
PH7_PRIVATE void PH7_NativeSetAttrObj(ph7_vm *pVm,ph7_class_instance *pObj,const char *zName,
	ph7_class_instance *pVal);
PH7_PRIVATE void PH7_NativeResultObject(ph7_context *pCtx,ph7_class_instance *pObj);
/*
 * php's InternalIterator: the Iterator a native IteratorAggregate answers when the
 * PHP it replaced was a GENERATOR -- the one body a C method cannot be. It is one
 * class in php too, wrapping whatever internal iterator the aggregate handed over,
 * so PHL gives it the same shape: fixed state slots on the iterator, and a vtable
 * on the AGGREGATE'S CLASS (ph7_class::pIterVtab, php's get_iterator handler) that
 * knows how to position and advance that aggregate's cursor. current()/key()/valid()
 * need no vtable entry -- they read the slots the two below leave behind.
 */
struct PH7_NativeIterVtab
{
	void (*xRewind)(ph7_vm *pVm,ph7_class_instance *pIt); /* settle on the first element */
	void (*xNext)(ph7_vm *pVm,ph7_class_instance *pIt);   /* settle on the one after */
	/* Optional: publish the cursor back onto the AGGREGATE, for a class that shows
	 * its walk as one of its own properties. DatePeriod is the case -- its
	 * `current` is the cursor, and php writes it from every iterator method rather
	 * than from the walk itself, so `getIterator()` alone leaves it where the last
	 * walk left it and the first valid()/current()/key()/rewind()/next() moves it.
	 * Called by the InternalIterator methods, never by the vtable's own halves. */
	void (*xPublish)(ph7_vm *pVm,ph7_class_instance *pIt);
	/* Optional: may this iterator be WALKED at all? Answered per call rather than
	 * once at creation because php refuses at the walk and not at the door --
	 * DatePeriod::getIterator() on an object nobody constructed hands back a real
	 * InternalIterator there, and the DateObjectError arrives at the first
	 * rewind(). Non-zero means the guard raised; the method then answers nothing
	 * and the host-call boundary reports the throw. */
	int (*xGuard)(ph7_context *pCtx,ph7_class_instance *pIt);
	/* Optional: php's iterator for this class has NO rewind function (the DOM
	 * node lists and maps). InternalIterator::rewind() then succeeds only while
	 * no next() has run -- PH7_NATIVE_IT_POS still 0 -- and is otherwise the
	 * Error "Iterator does not support rewinding". */
	int bNoRewind;
	/* Optional: key() answers PH7_NATIVE_IT_KEY even once the walk is over --
	 * php's InternalIterator::key() asks the iterator's get_current_key with no
	 * validity check, and Dom\TokenList's answers its counted position. */
	int bKeyPastEnd;
};
/* The state slots, private to InternalIterator and shared by every vtable:
 * the aggregate, the value and key at the cursor, an integer cursor and a spare
 * one for the vtable's own bookkeeping, and whether the walk is over. */
#define PH7_NATIVE_IT_SRC  "__src"
#define PH7_NATIVE_IT_CUR  "__cur"
#define PH7_NATIVE_IT_KEY  "__key"
#define PH7_NATIVE_IT_POS  "__pos"
#define PH7_NATIVE_IT_AUX  "__aux"
#define PH7_NATIVE_IT_DONE "__done"
#define PH7_NATIVE_IT_PRIV "__priv"   /* a walk's own cursor object, never handed out */
PH7_PRIVATE sxi32 PH7_VmInstallNativeIterator(ph7_vm *pVm);
PH7_PRIVATE ph7_class_instance * PH7_NativeIteratorNew(ph7_vm *pVm,ph7_class_instance *pSrc);
/*
 * Each class method is parsed out and stored in an instance of the following
 * structure.
 * PH7 introduced some powerfull extensions to the PHP 5 programming
 * language like function overloading,type hinting,complex default
 * arguments and many more.
 * Please refer to the official documentation for more information.
 */
struct ph7_class_method
{
	ph7_vm_func sFunc;   /* Compiled method body */
	SyString sVmName;    /* Automatically generated name assigned to this method.
						  * Typically this is "[class_name__method_name@random_string]"
						  */
	sxi32 iProtection;   /* Protection level [i.e: public,private,protected] */
	sxi32 iFlags;        /* Methods configuration */
	sxi32 iCloneDepth;   /* Clone depth [Only used by the magic method __clone ] */
    sxu32 nLine;         /* Line on which this method was defined */
	ph7_class_method *pAliasOf; /* A trait adaptation alias (`h as g`): the method it was
	                      * copied from. The copy is a method of its own -- its name, its
	                      * VM name and its static variables -- so this is the one place
	                      * that still says which method it came from. 0 otherwise. */
};
/*
 * Each active object (class instance) is represented by an instance of
 * the following structure.
 */
struct ph7_class_instance
{
	ph7_vm *pVm;        /* VM that own this instance */
	ph7_class *pClass;  /* Object is an instance of this class */
	SyHash hAttr;       /* Hashtable of active class members */
	sxi32 iRef;         /* Reference count */
	sxi32 iFlags;       /* Control flags */
	sxu32 nObjId;       /* Per-instance handle id: php's object-store slot, reused once
	                     * freed (pVm->aFreeObjId). Drives spl_object_id/hash + var_dump #N. */
	sxu32 nGcRoot;      /* 1-based row in the collector's root buffer, 0 while unbuffered */
	sxu8 iGcColor;      /* PH7_GC_* -- see vm_gc.c */
	sxu32 nEnumOrd;     /* An enum case's creation rank (pVm->nEnumCaseSeq), 0 otherwise:
	                     * the order php's sorts give two cases, which is their objects'
	                     * addresses there. nObjId cannot stand in -- freed ids are reused. */
	PH7_AttrIter *pActiveIters; /* Walks of hAttr currently in flight over this object
	                     * (foreach, array_walk). A property removed under one of them
	                     * advances its cursor; one appended re-arms an exhausted one. */
};
/*
 * ph7_class_instance::iFlags bit set while the object's __clone() magic method
 * runs. PHP 8.3 lets __clone() re-initialize the cloned object's readonly
 * properties, so the readonly store guard consults this flag on the executing
 * $this. (Other iFlags bits are declared privately in their owning .c file:
 * 0x001 destroyed, 0x002 dumping, 0x004 fcc-bound.)
 */
#define CLASS_INSTANCE_DESTROYED 0x001 /* Instance is released (oo.c's teardown latch;
                                        * read by the cycle collector, which must not
                                        * walk a table being torn down) */
/* ph7_class_instance::iFlags bit: php's GC_PROTECT_RECURSION for an object -- the
 * instance counterpart of HASHMAP_DUMPING, and read through the same predicate. */
#define VM_INSTANCE_DUMPING 0x002
/* ...and var_export's own, for an object whose class php gives property GUARDS
 * (__get/__set/__isset/__unset/__debugInfo, inherited too): php then protects
 * each purpose with its own bit (ZEND_GUARD_RECURSION_EXPORT apart from _DEBUG),
 * so a __debugInfo() that var_export()s $this while var_dump() is inside it sees
 * no cycle. An unguarded object keeps the one shared bit. */
#define VM_INSTANCE_EXPORTING 0x8000
#define VM_INSTANCE_CLONING 0x008
/*
 * ph7_class_instance::iFlags bit: this object's __destruct has already been reached for
 * (or the refusal that stands in for it raised), so no later teardown may run it a second
 * time. php keeps the same bit (IS_OBJ_DESTRUCTOR_CALLED) for the same reason -- its
 * shutdown pass calls destructors on objects it does NOT free, and the free that follows
 * must not repeat them. Distinct from CLASS_INSTANCE_DESTROYED 0x001 (oo.c), which says
 * the whole instance is gone. 0x080 because 0x002..0x040 are claimed by unrelated readers
 * of this same word, each on its own kind of object.
 */
#define CLASS_INSTANCE_DTOR_CALLED 0x080
/*
 * ph7_class_instance::iFlags bit: php's GC_PROTECT_RECURSION for an object worn by the
 * COMPARISON walk -- the instance counterpart of HASHMAP_COMPARING, set on the LEFT
 * instance while PH7_ClassInstanceCmp walks its properties, exactly where
 * zend_std_compare_objects protects o1. An object that is its own descendant is refused
 * with php's "Nesting level too deep - recursive dependency?" instead of recursing
 * forever. 0x100 because 0x001..0x080 are claimed by unrelated readers of this word.
 */
#define VM_INSTANCE_COMPARING 0x100
/*
 * ph7_class_instance::iFlags bit set once this object's LAZY native properties
 * (PH7_CLASS_ATTR_NATIVE_LAZY) have been installed. It is the difference between
 * "the constructor has never run, so the name is not a property of this object at
 * all" and "the table exists and this one name was unset()" -- the first is php's
 * dynamic-property creation on a write and an undefined-property warning on a
 * read, the second re-creates the declared slot the ordinary way.
 */
#define VM_INSTANCE_LAZY_DONE 0x010
/*
 * ph7_class_instance::iFlags bit: php 8.4's LAZY GHOST, not yet initialized
 * (ReflectionClass::newLazyGhost). Its initializer and the defaults it restores on
 * a throw live in pVm->hLazy; each slot still waiting carries VM_CLASS_ATTR_LAZY.
 * 0x800 because the bits below are claimed by unrelated readers of this word.
 */
#define VM_INSTANCE_LAZY_GHOST 0x800
/*
 * ph7_class_instance::iFlags bit: php 8.4's LAZY PROXY (ReflectionClass::newLazyProxy).
 * Set for the proxy's whole life; VM_INSTANCE_LAZY_GHOST beside it means "not yet
 * initialized", as it does for a ghost. An initialized proxy's record holds the real
 * instance, and every property access is forwarded to it.
 */
#define VM_INSTANCE_LAZY_PROXY 0x1000
/* The throwable a force-closed fiber is unwound with: php's "graceful exit", which
 * runs every finally on the way out and is matched by no catch (VmThrowExceptionStep
 * skips the scan, and no finally's new exception takes it as its previous). It never
 * leaves the fiber: the release that raised it drops it there. */
#define VM_INSTANCE_GRACEFUL_EXIT 0x4000
/* ph7_class_instance::iFlags bit: php's per-object JSON recursion guard
 * (ZEND_GUARD_PROTECT_RECURSION(guard, JSON)), set while the object's
 * jsonSerialize() runs. It belongs to the OBJECT, not to one json_encode() call:
 * a json_encode($this) from inside jsonSerialize() -- or from a __debugInfo() a
 * var_dump there reaches -- is JSON_ERROR_RECURSION. */
#define VM_INSTANCE_JSON_SERIALIZING 0x2000
/*
 * Is this instance slot kept OUT of every surface that shows the object? Two
 * unrelated reasons say yes: the class calls it an engine slot
 * (PH7_CLASS_ATTR_HIDDEN) or this one OBJECT hides it (VM_CLASS_ATTR_UNSEEN).
 * Class-level members are not the object's either, so the one test covers all
 * three.
 */
#define PH7_ATTR_UNPRESENTED(pVmAttr) \
	(((pVmAttr)->pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT \
	                              |PH7_CLASS_ATTR_HIDDEN)) != 0 \
	 || ((pVmAttr)->iState & VM_CLASS_ATTR_UNSEEN) != 0)
/*
 * Is this DECLARED attribute absent from the object because its class declares it
 * LAZILY and nothing has installed the set yet? The two miss paths -- a property
 * write and a by-reference bind -- ask before they re-create a declared slot.
 */
#define PH7_ATTR_LAZY_ABSENT(pAttr,pInst) \
	((((pAttr)->iFlags & PH7_CLASS_ATTR_NATIVE_LAZY) != 0) \
	 && (((pInst)->iFlags & VM_INSTANCE_LAZY_DONE) == 0))
/*
 * A single instruction of the virtual machine has an opcode
 * and as many as three operands.
 * Each VM instruction resulting from compiling a PHP script
 * is stored in an instance of the following structure.
 */
struct VmInstr
{
	sxu8  iOp; /* Operation to preform */
	sxu8  bStrict; /* strict_types mode of the COMPILATION UNIT this instruction came from.
	                * Stamped by PH7_VmEmitInstr beside nLine, and published to
	                * pVm->bCurStrict under the same nLine != 0 gate, so an engine-dispatched
	                * call (a magic method, a property hook) can bind its arguments under the
	                * CALLING file's mode — php's rule — instead of always coercing. Sits in
	                * the padding after iOp: sizeof(VmInstr) is unchanged. */
	sxu8  bDiscard; /* PH7_OP_CALL only: php's !RETURN_VALUE_USED. The statement that owns
	                * this call throws its answer away (`f();`, not `$x = f();` and not
	                * `f() + 1;`), which is the one thing a #[\NoDiscard] callee warns
	                * about. Set by the codegen at the statement-discard site and cleared
	                * by a `(void)` cast in front of it, which is php's way of saying the
	                * drop is deliberate. Padding after bStrict, like bStrict itself.
	                * On a static PH7_OP_MEMBER, PH7_OP_NEW and PH7_OP_LOAD_FCC it means
	                * something else, since none of them is a call's result: the class
	                * operand is the WRITTEN keyword self/static/parent. php resolves
	                * the three only there -- the same string held in a variable is a
	                * class name nothing can be called (`Class "self" not found`).
	                * OP_IS_A says the same in its iP1. On an INSTANCE PH7_OP_MEMBER
	                * (iP1 == 0) and on PH7_OP_LOAD_IDX it is a third thing: the fetch
	                * belongs to a constant expression, which reads an enum case's
	                * property and no other object's, and subscripts no object at all
	                * (PH7_GenMarkConstExpr). */
	sxu8  bRefSrc; /* PH7_OP_MEMBER only. 6, on a static class-CONSTANT fetch: it belongs to a
	                * constant expression (PH7_GenMarkConstExpr), whose "Undefined constant"
	                * names the class as written. 3: the container of a read-modify-write, which warns
	                * before it creates a name (on a READ or a PH7_MEMBER_WRITE fetch); 4: the
	                * object any other property write reaches through; 5: the object an
	                * unset() reaches through, silent on a non-object. All are 1's
	                * creating read. 1: this property fetch is a reference SOURCE --
	                * php's `zend_compile_var(source, BP_VAR_W)`, the fetch a `=&` bind, a
	                * `[&$o->p]` element and a by-reference `foreach` make. It stays a
	                * PH7_MEMBER_READ (a handler-backed property still hands back a COPY),
	                * but a MISSING name is CREATED rather than warned about, exactly as a
	                * write would create it. Padding after bDiscard, like bStrict itself.
	                * On a static METHOD member (iP1==1, iP2==PH7_MEMBER_METHOD) it means
	                * something else, since no property is fetched there: the name was the
	                * literal `__construct`, which php resolves as the class's constructor
	                * rather than as a method (vm_ops_oo.c) -- or, as 2, that the name is
	                * the hidden hook method a `parent::$x::get()` was rewritten into,
	                * the only call allowed to reach one (PH7_TK_HOOK_CALL). */
	sxi32 iP1; /* First operand */
	sxu32 iP2; /* Second operand (Often the jump destination) */
	sxu32 nAux; /* A per-instruction scratch word the RUNTIME owns, zero until it writes
	             * one. Two opcodes use it, each for an answer that cannot change under it:
	             *
	             *   PH7_OP_LOAD      the length of the variable NAME in p3. The name is a
	             *   PH7_OP_STORE     NUL-terminated compile-time buffer, and measuring it
	             *                    again on every execution was ~2% of a phpcs run.
	             *                    Written by VmNumberLocals for a body it walks, and
	             *                    lazily on first execution for one it does not.
	             *   PH7_OP_CALL_INIT the pVm->nCallableGen this call site was last screened
	             *                    at, written only when the callee is a compile-time
	             *                    constant (the push behind it is an OP_LOADC).
	             *   PH7_OP_LOADC     how many times this site has run, capped at two -- a
	             *                    site that runs once can never repay a cache record.
	             *   PH7_OP_CALL      the same count, for the same reason (VmCallSiteFor).
	             *
	             * Lives in the padding after iP2, so VmInstr is still 32 bytes and the
	             * bytecode costs nothing extra. */
	void *p3;  /* Third operand (Often Upper layer private data) */
	sxu32 nLine; /* Source line this instruction was compiled from (0 = unknown).
	              * Stamped by PH7_VmEmitInstr from the codegen's current token, so
	              * every one of its ~150 call sites keeps its signature. */
	sxu32 nSite; /* Two opcodes' worth of "this SITE already knows the answer", sharing one
	              * word because no instruction is ever both.
	              *
	              *   PH7_OP_CALL      this site's entry in pVm->aCallSite, plus one (0 = it
	              *   PH7_OP_LOADC     has never asked for one). A CALL remembers which
	              *                    function table entry its callee NAME resolved to; a
	              *                    LOADC which hConstant entry its constant name did.
	              *                    Both are a name hashed once instead of once per
	              *                    execution -- see VmCallSite.
	              *   PH7_OP_LOAD      the NUMBER this body gave the variable in p3, plus
	              *   PH7_OP_STORE     one (0 = the body was never numbered, or the name
	              *                    did not fit PH7_VAR_SLOT_MAX). It indexes the running
	              *                    frame's aLocalSlot -- see VmNumberLocals.
	              *
	              * Lives in the trailing padding after nLine, so VmInstr is still 32 bytes. */
};
/*
 * Named-argument metadata attached to PH7_OP_CALL instructions via p3.
 * Also carries the namespace-qualification flag formerly stored as p3=(void*)1.
 */
struct VmCallArgMap
{
	sxu8 bHasNamed;      /* 1 if any argument uses name: syntax */
	sxu8 bFromUnpack;    /* 1 when this is the EFFECTIVE map an argument UNPACK
	                      * produced (VmBuildEffectiveArgMap). php words its
	                      * positional-after-named refusal with a trailing
	                      * ` during unpacking` only there; the same rule broken by
	                      * call_user_func_array's array gets the bare sentence. */
	sxu8 bIsNamespaced;  /* 1 if compiler namespace-qualified the call */
	sxu8 bNotFrameless;  /* 1 for a namespaced call written in the ARGUMENTS of another
	                      * namespaced call php makes frameless (`trim(implode(...))`):
	                      * php's compiler never makes the inner one frameless, to keep
	                      * the two-branch code from nesting (in_jmp_frameless_branch) */
	sxu8 bStrict;        /* 1 if the call site's file declared strict_types=1 */
	sxu32 nOrigNameLit;  /* Original (unqualified) name-literal index + 1, stored
						  * when the CALL handler namespace-qualified the name so
						  * a following NEW can re-qualify with CLASS imports.
						  * 0 = unset. (Formerly abused OP_CALL's iP2, colliding
						  * with the hasSpread flag: `new N\C(...$args)`.) */
	sxu32 nNewClassInstr;/* Instruction index + 1 of the class-name push, for a call node
	                      * that is a `new`'s operand. The reorder puts that push before
	                      * the constructor arguments, so the NEW codegen can no longer
	                      * find it by peeking one instruction back. 0 = unset. */
	sxu8 bArgShapes;     /* 1 when the two masks below describe THIS call's argument
						  * positions. The compiler sets it for every call whose actual
						  * positions survive to the runtime stack unchanged — i.e. no
						  * spread and at most 31 arguments. 0 means "unknown shapes":
						  * the by-ref binders fall back to their runtime nIdx test. */
	sxu32 nNonLvalMask;  /* bit N: argument N is a HARD non-lvalue (a literal, an operator
						  * result, a cast, a class constant, `@$x`, `$o?->p`, an assignment
						  * — php's `zend_is_variable` says no and it is not a call either).
						  * Binding one to a by-ref parameter is php's catchable
						  * `Argument #N ($p) could not be passed by reference` Error, raised
						  * at the CALL before the callee's ZPP runs. */
	sxu32 nTempCallMask; /* bit N: argument N is the RESULT of a call or a `new` — php's
						  * SEND_VAR_NO_REF: an E_NOTICE ("Only variables should be passed
						  * by reference") and then it operates on the temporary. */
	sxu32 nTempDimMask;  /* bit N: argument N is an ELEMENT of a temporary (`[1][0]`, `K[0]`):
						  * a by-ref parameter fetches it for writing, which php refuses
						  * with "Cannot use temporary expression in write context" */
	sxu32 nConstStrMask; /* bit N: argument N is a string LITERAL with nothing interpolated
						  * -- php's ZEND_AST_ZVAL string, which its compiler can read. Its
						  * sprintf() fold keys on the format being one (see bFoldedCallee). */
	sxu32 nTotal;        /* Total number of compile-time arguments */
	SyString *aNames;    /* Array of nTotal names. nByte==0 means positional. */
	const sxu32 *aRun;   /* Effective (unpack) maps only, one per slot like aNames: which
						  * argument of the call as WRITTEN the slot came from. php forgets
						  * a named argument at the end of each unpack, so a positional one
						  * after it is refused only inside the SAME unpack; a later unpack
						  * binds it after the highest parameter bound so far. 0 = the list
						  * is one run (call_user_func_array's array, a compile map). */
	SyString sNewAnon;   /* An anonymous class's `new class(...)` only: the synthesized
						  * name of the class it instantiates. Its list is compiled from
						  * raw tokens with that name pushed AFTER the arguments, so a
						  * named argument's send-time screen (PH7_ROT_ANON) finds the
						  * class here instead of below the argument region. {0,0}
						  * everywhere else; bytes live in the map's own tail. */
	const sxu8 *aKeepRef; /* call_user_func_array() only, one per slot: 1 where the array's
						  * element is a REFERENCE. php's zend_call_function leaves a
						  * reference whole for a __call/__callStatic trampoline, so the
						  * catch-all's $args holds it (PH7_VmDispatchMagicCall). 0 elsewhere. */
	sxu32 *aArgLine;     /* each argument's start line, or 0: present only when a temp-call
	                      * argument (nTempCallMask) starts on a line other than the call's,
	                      * since php's "Only variables" notice is the SEND's and names ITS
	                      * line */
};
/*
 * A class declaration whose parent/interface/trait could not be resolved at
 * compile time (the enclosing file's statements — spl_autoload_register — had
 * not executed yet). The compiler captures the declaration's SOURCE plus a
 * reconstructed namespace/use-import prefix and defers the whole compile to
 * OP_CLASS_DEFER at the declaration's execution point (VmExecDeferredClass,
 * vm_include.c), where the autoloader is live. aRequired lists the names that
 * were missing; each still-missing one throws php's catchable
 * `Class/Interface/Trait "X" not found` Error before the re-compile runs.
 */
typedef struct VmDeferredReq VmDeferredReq;
struct VmDeferredReq
{
	SyString sName;  /* Fully-qualified name (allocator-owned) */
	sxu8 cKind;      /* PH7_DEFER_KIND_* — picks the not-found noun */
};
#define PH7_DEFER_KIND_CLASS     0
#define PH7_DEFER_KIND_INTERFACE 1
#define PH7_DEFER_KIND_TRAIT     2
typedef struct VmDeferredClass VmDeferredClass;
struct VmDeferredClass
{
	SyString sText;     /* Re-compilable chunk: namespace + use-imports prefix +
						 * the declaration source (anon: wrapped in `if (false) { new ... }`) */
	SyString sSelfName; /* FQN the compile must install (anon: the synthesized name) —
						 * the post-eval existence check */
	SyString sAnonName; /* Synthesized anonymous-class name to inject via
						 * pVm->sDeferAnonName ({0,0} for a named declaration) */
	SySet aRequired;    /* VmDeferredReq — names unresolved at compile time */
	sxu32 nLine;        /* Declaration line (diagnostics) */
	sxu8 bDone;         /* 1 once the declaration executed successfully (idempotent site) */
	sxu8 bChecked;      /* 1 when the file's compile already ran the body's compile-time
						 * refusals (bDeclCheck), so the re-compile prints no warning again */
};
/*
 * PH7_OP_CLASS_OBLIGE's p3: the variance pairs a class's compile-time link could
 * not decide because a class they name was not loaded -- an interface's get-only
 * property, a method parameter or return. php leaves such a class undeclared until
 * its statement runs, autoloads every name the checks left unresolved, and checks
 * again; a pair still open then is refused (OoSettleObligations, oo.c).
 */
typedef struct VmClassOblige VmClassOblige;
struct VmClassOblige
{
	ph7_class *pBase;   /* the class whose member is the PARENT side, as the check got it */
	ph7_class *pSub;    /* ...and the class being linked */
	void *pParent;      /* ph7_class_method or ph7_class_attr */
	void *pChild;
	sxu8 bProp;         /* 1: a property pair (OoCheckPropRedeclare), 0: a method's */
	sxu8 bCtorExempt;   /* the method check's own flag */
};
typedef struct VmClassObligeSet VmClassObligeSet;
struct VmClassObligeSet
{
	SySet aOblige;      /* VmClassOblige, in link order */
	SySet aName;        /* SyString: the unresolved class names, in php's lookup order */
	sxu8 bDone;         /* settled once; the statement can run again (a loop, an include) */
	ph7_class *pClass;  /* the class whose declaration owes these pairs */
	VmClassObligeSet *pOuter; /* the set being settled when this one began (ph7_vm::pSettling) */
};
/*
 * PH7_OP_CONST_DECL's p3: what a global `const` statement declares once its
 * initializer -- compiled inline just before it -- has left the value on the stack.
 */
typedef struct VmConstDecl VmConstDecl;
struct VmConstDecl
{
	SyString sName;  /* Namespace-qualified name as written (VM-lifetime buffer) */
	SyString sFile;  /* Declaring file */
	sxu32 nLine;     /* The `const` keyword's line: php blames every name in the list on it */
	SySet aAttrs;    /* #[...] groups (ph7_attribute), handed to the constant record */
};
/* Each active class instance attribute is represented by an instance
 * of the following structure.
 */
typedef struct VmClassAttr VmClassAttr;
/*
 * One property SLOT on one object -- the engine's per-instance record, and the
 * engine's single most numerous heap object after the array node: 128,024 of them
 * live at the peak of the ecosystem gate's phpcs step.
 *
 * It carries ONE holder pointer, not two. It used to name both the instance the
 * slot belongs to and the class that owns the property, and the second was
 * derivable from the first at every site that ever set it: an instance record is
 * built by PH7_VmCreateClassInstanceFrame, whose `pClass` IS `pObj->pClass`, and
 * the two dynamic-property doors write `pThis->pClass` beside `pThis`. The only
 * records that are not an instance's are the class's own statics, which have no
 * instance at all -- so one pointer says both, and VM_CLASS_ATTR_CLASSHELD says
 * which kind it is.
 *
 * That is not a tidy-up, it is a bucket. The struct was 32 bytes, and a pool
 * request of 32 needs 40 with its header and so lands in the 64-byte bucket --
 * 7.81 MB at peak against 3.91 MB asked for, the census's only row of 100%
 * rounding waste. At 24 it needs 32 exactly and lands in the 32-byte bucket.
 * KEEP IT AT 24 BYTES: one more field of any size doubles this row again.
 *
 * Read it through PH7_VmAttrOwner / PH7_VmAttrInst below; nothing outside them
 * should touch pHolder.
 */
struct VmClassAttr
{
	ph7_class_attr *pAttr; /* Class attribute */
	void *pHolder;         /* The ph7_class_instance this slot belongs to, or -- when
	                        * VM_CLASS_ATTR_CLASSHELD is set -- the ph7_class whose own
	                        * static it is. The store filter reaches the instance for
	                        * ph7_class::xSet, which is a handler ON AN OBJECT (php's
	                        * write_property takes the object); DateInterval's writes its
	                        * own microsecond slot from there. The record lives in the
	                        * holder's hAttr and dies with it, so this never outlives
	                        * what it names. */
	sxu32 nIdx;            /* Memory object index */
	sxi32 iState;          /* Per-instance state: VM_CLASS_ATTR_UNINIT */
};
/* Per-instance slot state: this slot of a lazy ghost is still waiting for the
 * initializer (presented as php presents an unset slot -- a typed one reads as
 * uninitialized, an untyped one is not there at all). */
#define VM_CLASS_ATTR_UNSET   0x400 /* With UNINIT: a typed property unset() emptied, which php keeps
                                    * apart from one never written -- both read "must not be
                                    * accessed before initialization", but the magic methods are
                                    * asked about an unset one (the lazy-initialization idiom).
                                    * Meaningless without UNINIT, so any store retires it. */
#define VM_CLASS_ATTR_LAZY    0x100
#define VM_CLASS_ATTR_REINIT  0x80  /* A readonly property __clone() may still re-initialize, once
                                     * (php's IS_PROP_REINITABLE): set on the clone's initialized
                                     * readonly slots for the call, spent by the first write */
#define VM_CLASS_ATTR_REFTYPED 0x200 /* A REFBOUND typed property registered the store filter on the
                                      * slot it is bound to (`$o->n = &$x` keeps checking writes
                                      * through $x). Keyed by this attribute's own nIdx, so whoever
                                      * rebinds, unbinds or frees it drops the entry first. */
#define VM_CLASS_ATTR_UNINIT  0x01 /* Typed property never written (PHP 7.4+); also the
                                    * write-once latch for readonly properties (cleared on
                                    * the first successful write — see VmEnforcePropertyTypeOnStore) */
#define VM_CLASS_ATTR_RDONLY  0x08 /* php's read-only handler property, marked on the INSTANCE:
                                    * a plain store and an unset() refuse with `Property p is
                                    * read only` while every path that takes a POINTER to it
                                    * goes through (a compound assign, `++`, `??=`, a
                                    * reference bind). It is per-OBJECT rather than per-class
                                    * because php's own handler is: a PDOStatement nobody
                                    * built a cursor for takes the write, and only one
                                    * carrying a statement refuses. */
#define VM_CLASS_ATTR_UNSEEN  0x10 /* Per-INSTANCE presentation hide: the slot reads, writes and
                                    * answers isset() the way it always did, and every surface
                                    * that SHOWS an object -- var_dump/print_r/var_export, the
                                    * (array) cast, get_object_vars, foreach, json_encode,
                                    * serialize, http_build_query and Reflection's object dump
                                    * -- walks past it. php's from-string DateInterval is the
                                    * case: it answers `$i->d` from the string it kept while
                                    * presenting `from_string` and `date_string` alone. */
#define VM_CLASS_ATTR_TYPE_DEFER 0x04 /* Typed STATIC property whose eagerly-evaluated DEFAULT failed
                                       * its type check at class mount. php evaluates static defaults
                                       * lazily, so the failure is deferred: any static-property access
                                       * on the class (read/write/isset, any property) and any
                                       * instantiation throws the catchable "Cannot assign <kind> to
                                       * property C::$s of type T" TypeError; a never-touched class
                                       * stays silent. Raised by PH7_VmMaterializeClassStatics, which
                                       * also sets the flag when a DEFERRED default (the sibling
                                       * PH7_CLASS_ATTR_STATIC_DEFER) evaluates at first access and
                                       * only then fails its type check. */
#define VM_CLASS_ATTR_REFBOUND 0x02 /* Property is bound to a reference (`$o->p =& $x`): its nIdx
                                    * slot is SHARED with (and pinned by) the source variable, so
                                    * PH7_VmReleaseInstanceAttr must NOT release/recycle it — the
                                    * surviving alias would dangle. Mirrors the use(&$x) pin. */
#define VM_CLASS_ATTR_CLASSHELD 0x40 /* pHolder is the ph7_class whose STATIC this slot is,
                                     * not a ph7_class_instance. A static belongs to the class
                                     * and is filed in every instance's hAttr as well, so the
                                     * record has no instance behind it -- which is exactly
                                     * what "no instance" used to be spelled as a NULL pInst
                                     * beside a non-NULL pOwner. */
#define VM_CLASS_ATTR_REFSRCPIN 0x20 /* Property is the SOURCE of a reference (`$r =& $o->p`,
                                     * `$q->p =& $o->p`, `foreach ($o->p as &$v)`): php makes both
                                     * ends references, and the other end pins the slot. A property
                                     * is not a holder the reference table can NAME, so the slot's
                                     * only recorded holder was that pin -- and when the other end
                                     * died, the unpin freed the value out from under THIS property,
                                     * which then read NULL. The bit says this property holds one
                                     * counted pin of its own, given back when it is released. */
 /*
 * The two questions the one holder pointer answers.
 *
 * PH7_VmAttrInst -- the object this slot sits on, or 0 for a class static, which is
 * the NULL pInst every caller used to test for.
 * PH7_VmAttrOwner -- the class that owns the property, for the diagnostics in
 * vm_error.c. For an instance record that is the instance's own class, which is what
 * the frame builder wrote there by hand (its `pClass` is `pObj->pClass`); for a
 * static it is the holder itself.
 */
SX_STATIC_INLINE ph7_class_instance * PH7_VmAttrInst(const VmClassAttr *pVmAttr)
{
	if( pVmAttr->iState & VM_CLASS_ATTR_CLASSHELD ){
		return 0;
	}
	return (ph7_class_instance *)pVmAttr->pHolder;
}
SX_STATIC_INLINE ph7_class * PH7_VmAttrOwner(const VmClassAttr *pVmAttr)
{
	if( pVmAttr->iState & VM_CLASS_ATTR_CLASSHELD ){
		return (ph7_class *)pVmAttr->pHolder;
	}
	return pVmAttr->pHolder ? ((ph7_class_instance *)pVmAttr->pHolder)->pClass : 0;
}
/* The two ways a record is filed. Both leave iState's other bits alone, so a caller
 * may set its state before or after saying who holds the slot. */
SX_STATIC_INLINE void PH7_VmAttrSetInst(VmClassAttr *pVmAttr,ph7_class_instance *pInst)
{
	pVmAttr->pHolder = (void *)pInst;
	pVmAttr->iState &= ~VM_CLASS_ATTR_CLASSHELD;
}
SX_STATIC_INLINE void PH7_VmAttrSetClass(VmClassAttr *pVmAttr,ph7_class *pClass)
{
	pVmAttr->pHolder = (void *)pClass;
	pVmAttr->iState |= VM_CLASS_ATTR_CLASSHELD;
}
/* Forward reference */
typedef struct VmSlot VmSlot;
struct VmSlot
{
	sxu32 nIdx;      /* Index in pVm->aMemObj[] */
	void *pUserData; /* Upper-layer private data */
};
/*
 * The segmented memory-object table.
 *
 * aMemObj used to be one doubling SySet: every value pointer died on any growth,
 * the doubling realloc moved a whole 33 MB block, and the buffer never shrank.
 * Here the value slots live in FIXED-SIZE segments (VM_MEMPOOL_SEG_SLOTS each,
 * one pool allocation per segment), addressed by the same flat nIdx the engine
 * has always carried -- the split is a shift and a mask here, in the accessor,
 * so every caller's index means what it always meant. A value's address never
 * moves, growth appends a segment instead of copying the table, and a fully-free
 * trailing segment is handed back on truncate.
 *
 * SEGMENT SIZE is a floor, not just a granularity: the first segment is
 * allocated when the VM is, so every VM pays for one whether it holds three
 * values or three hundred thousand. 256 slots is 16 KB, which is what the
 * SySetAlloc(&pVm->aMemObj,0xFF) this replaced opened with -- deliberately, so
 * that segmenting the table did not raise the per-VM floor. It matters in two
 * places that are not this box: the -S server caches PHL_VM_CACHE_SIZE (16) VMs,
 * so the floor is paid sixteen times, and on ESP32-S3 internal RAM dips to 32 KB
 * free, where a 256 KB opening allocation is not a cost but a failure.
 * The price of a small segment is one direct block and one segment-table entry
 * per 256 slots: at the phpcs peak of record (~356K slots) that is ~1,400
 * segments, ~33 KB of allocator headers and a 2,048-entry pointer table -- under
 * 0.04% of the peak. Override with -DPH7_VM_MEMPOOL_SEG_SHIFT=n for a target
 * that wants a different trade; nothing but the two constants below depends on it.
 *
 * Freed slots form a single INTRUSIVE free list threaded through the slots'
 * own (dead) nIdx word -- VmMemPoolFreeSlot writes the link into the slot, so
 * slot reuse is O(1) and costs zero extra memory. nFreeHead is the head, or
 * SXU32_HIGH when the list is empty. This replaced the aFreeObj SySet, which
 * grew one 16-byte VmSlot per free index to describe exactly what the link now
 * describes for free. Because the link lives INSIDE the slot, a slot on the
 * list carries MEMOBJ_POOLFREE: a second free of the same index would otherwise
 * write the head into the slot the head already points at, and every later
 * reserve would hand out that one slot forever. The old stack merely handed the
 * index out twice and drained; this one would not.
 */
#ifndef PH7_VM_MEMPOOL_SEG_SHIFT
#define PH7_VM_MEMPOOL_SEG_SHIFT 8
#endif
#define VM_MEMPOOL_SEG_SHIFT  PH7_VM_MEMPOOL_SEG_SHIFT
#define VM_MEMPOOL_SEG_SLOTS  (1u << VM_MEMPOOL_SEG_SHIFT)
#define VM_MEMPOOL_SEG_MASK   (VM_MEMPOOL_SEG_SLOTS - 1u)
typedef struct VmMemPool VmMemPool;
struct VmMemPool
{
	SyMemBackend *pAllocator; /* Memory backend the segments come from */
	ph7_value   **apSeg;      /* Segment pointer table (VM_MEMPOOL_SEG_SLOTS slots each) */
	sxu32         nSeg;       /* Segments currently allocated */
	sxu32         nCap;       /* Capacity of apSeg */
	sxu32         nUsed;      /* Logical slots in use -- SySetUsed(aMemObj) semantics */
	sxu32         nFreeHead;  /* First free slot, or SXU32_HIGH; freed slots chain through their nIdx */
};
/*
 * The nIdx'th slot of the pool, or NULL when the index is past the end -- the
 * same bounds contract SySetAt kept on the set this replaces, so a call site
 * that leaned on NULL for "that index has not been allocated" still works.
 * INLINE because this is the engine's hottest read: every array element,
 * property and variable is reached through it -- which is also why the shift and
 * the mask are the COMPILE-TIME constants and not fields of the pool. They can
 * only ever hold these two values, and reading them out of the struct would put
 * two loads and a variable shift on every value access to say what an immediate
 * already says.
 */
SX_STATIC_INLINE ph7_value * PH7_MemObjAt(VmMemPool *pPool,sxu32 nIdx)
{
	if( nIdx >= pPool->nUsed ){
		return 0;   /* Out of range */
	}
	return &pPool->apSeg[nIdx >> VM_MEMPOOL_SEG_SHIFT][nIdx & VM_MEMPOOL_SEG_MASK];
}
/*
 * Cycle-collector colours (vm_gc.c). php's, and Bacon & Rajan's before it.
 * BLACK is "in use", GREY "being trial-deleted", WHITE "counted zero",
 * PURPLE "buffered as a possible root", DEAD "proved garbage, being freed".
 * A container is born BLACK because its struct is zeroed.
 */
#define PH7_GC_BLACK   0
#define PH7_GC_GREY    1
#define PH7_GC_WHITE   2
#define PH7_GC_PURPLE  3
#define PH7_GC_DEAD    4
typedef struct VmGcRef VmGcRef;
/* One container, in the root buffer or in a traversal worklist. */
struct VmGcRef
{
	void *pPtr;  /* ph7_hashmap * or ph7_class_instance *; 0 once the row is spent */
	sxu8 bMap;   /* which of the two it is */
};
typedef struct VmRefObj VmRefObj;
typedef struct VmRefSpill VmRefSpill;
/*
 * The SECOND and later holder of each kind. Allocated only for a slot that really
 * has two names on it, or two array nodes -- which is what a PHP `&` reference is,
 * and which almost no slot is: an ordinary variable is named once and an ordinary
 * array element is pointed at by one node. Every slot used to carry both of these
 * sets inline (80 bytes) plus the 32-byte buffer each grew on its first row, so the
 * engine paid a reference's price for every variable and every element it created.
 */
struct VmRefSpill
{
	SySet aReference;  /* Holders beyond pEntry0 */
	SySet aArrEntries; /* Holders beyond pNode0 */
};
/* Reference-object body (vm.c reference machinery; shared with vm_builtin_var.c's unset).
 *
 * A record is the FALLBACK shape, not the ordinary one: apRefObj[nIdx] is a tagged
 * WORD (see VM_REF_TAG_* below) and only a slot whose answer will not fit in one
 * ever allocates this. */
struct VmRefObj
{
	SyHashEntry *pEntry0;     /* The one name bound to this slot; 0 once it is gone */
	ph7_hashmap_node *pNode0; /* The one array node pointing here; 0 once it is gone */
	VmRefSpill *pSpill;       /* The 2nd..nth holder of either kind; 0 while there is none */
	sxu32 nIdx;        /* Referenced object index -- also this record's cell in apRefObj[] */
	sxu32 nPin;        /* Holders the table cannot name, COUNTED so the last one to go
	                    * can release the slot: reference-bound properties (one per
	                    * binding, dropped when the property is released or re-bound).
	                    * A slot pinned by a site that never unpins (a use(&$x) capture,
	                    * a static, an enum case) leaves this 0 and relies on the
	                    * VM_REF_IDX_KEEP flag alone, which is a permanent pin. */
	sxi32 iFlags;      /* Configuration flags */
};
#define VM_REF_IDX_KEEP  0x001 /* Do not restore the memory object to the free list */
#define VM_REF_WAS_SHARED 0x002 /* Two holders (names, or a name and a counted pin) once
                                * shared the slot: php's IS_REFERENCE, which stays a
                                * reference after the second holder goes */
#define VM_REF_OWNER_KEEP 0x004 /* The permanent pin (VM_REF_IDX_KEEP) the slot's OWNER has on
                                * it -- a declared property's hold on its own value, a static's
                                * -- STILL stands beside nPin counted pins taken on top of it
                                * (`$q->p =& $o->p` binding to $o's slot). It counts as one
                                * holder of its own, the last counted pin going back leaves the
                                * slot KEEP, and PH7_VmSlotDropOwnerHold is what clears it. */
#define VM_REF_VEC_HOLD   0x008 /* An element of an array kept in the vector form (hashmap.c)
                                * holds the slot: the one holder the table counts without a
                                * node to name. NOT a pin -- PH7_VmSlotKeepPinned never answers
                                * it, since a pin says the slot lives for good and an element
                                * goes with its array -- and only PH7_VmSlotVec* change it. */
/*
 * apRefObj[nIdx] is ONE TAGGED WORD, not a pointer to a record.
 *
 * What the reference table has to say about the ordinary slot is one sentence long --
 * "this name holds it", "this array node points at it", "the object that declares it
 * holds it" -- and a whole heap record to say it is the engine's single largest
 * per-value cost. The word says the sentence itself; a record is allocated only when
 * the answer needs more than one holder, which a census of the ecosystem gate's phpcs
 * step puts at 14 of the 360264 records live at peak.
 *
 *   0                          nothing has ever been registered against the slot
 *   pEntry | VM_REF_TAG_NAME   exactly ONE holder: the name bound to the slot
 *   pNode  | VM_REF_TAG_NODE   exactly ONE holder: the array node pointing at it
 *   bits   | VM_REF_TAG_MARK   registered, NO NAMED holder; the rest of the word is
 *                              the pin count and the flags (this is both the spent
 *                              record a dropped holder leaves behind -- which is what
 *                              still returns the slot to the free pool -- and the
 *                              declared property's own VM_REF_IDX_KEEP)
 *   pRef   (tag 0, non-zero)   a VmRefObj *: two or more holders, or a pin beside one
 *
 * The two pointer tags ride in the low bits of a pool-allocated address; the allocator
 * keeps every chunk 8-aligned (see the alignment note on sxmem.c's OS methods), and a
 * pointer that is not 4-aligned falls back to a record rather than being tagged.
 */
#define VM_REF_TAG_MASK    3
#define VM_REF_TAG_FULL    0  /* a VmRefObj * */
#define VM_REF_TAG_NAME    1  /* a SyHashEntry * */
#define VM_REF_TAG_NODE    2  /* a ph7_hashmap_node * */
#define VM_REF_TAG_MARK    3  /* no pointer: pin count and flags in the upper bits */
#define VM_REF_MARK_KEEP   0x4        /* bit 2 of a MARK word: VM_REF_IDX_KEEP */
#define VM_REF_MARK_VEC    0x8        /* bit 3 of a MARK word: VM_REF_VEC_HOLD */
#define VM_REF_MARK_PIN    0x10       /* bit 4 and up: the counted pin */
#define VM_REF_MARK_PINMAX 0x07FFFFFF /* a pin count past this promotes to a record */
/* The tag of a word. Only the low two bits are read, so the cast may narrow. */
#define VM_REF_TAGOF(W)    (SX_PTR_TO_INT(W) & VM_REF_TAG_MASK)
/* VmObEntry struct moved to ph7int.h */

/*
 * Each catch [i.e catch(Exception $e){ } ] block is parsed out and stored
 * in an instance of the following structure.
 */
typedef struct ph7_exception_block ph7_exception_block;
typedef struct ph7_exception ph7_exception;
struct ph7_exception_block
{
	SySet aClasses;  /* Exception class names (SyString instances) for multi-catch */
	SyString sThis;  /* Instance name [i.e: $e..] */
	SySet *pByteCode;/* Compiled instructions of a DETACHED catch body (the path every
	                  * non-generator try takes; NULL for a ROOT C inline catch, which compiles
	                  * into the function's own array). Heap-allocated so its ADDRESS is stable:
	                  * a `break`/`continue` inside the body records this container in its
	                  * JumpFixup, resolved long after PH7_CompileCatch returned and after
	                  * sEntry grew (both would move an embedded SySet). */
	sxu32 iHandlerPc;/* ROOT C: inline PC where this catch body begins (0 = not inlined) */
	sxu32 nLine;     /* the `catch` keyword's line: where php's ZEND_CATCH binds the variable
	                  * (a destructor the binding runs is called from there) */
};
/*
 * Context for the exception mechanism.
 */
struct ph7_exception
{
	ph7_vm *pVm;    /* VM that own this exception */
	SySet sEntry;   /* Compiled 'catch' blocks (ph7_exception_block instance)
				     * container.
					 */
	SySet sFinally; /* Compiled 'finally' block bytecode (legacy; unused once ROOT C inlining lands) */
	SySet aWalks;   /* ph7_foreach_info* of the foreach statements this try's body holds in
	                 * the same function, outermost first: a throw the try takes ends their
	                 * live walks before the handler runs (php frees the iterators on the
	                 * way out). On the COMPILED record; an activation reads pCompiled's. */
	int iHasFinally;/* TRUE if a finally block was compiled */
	int iFinallyDone;/* TRUE if the finally block was already executed (legacy VmLocalExec path) */
	int iInlined;   /* ROOT C: TRUE when this try's catch/finally are inlined into the function
					 * bytecode (generator body). FALSE = legacy detached-mini-program path. */
	sxu32 iFinallyPc;/* ROOT C: inline PC where the finally body begins (0 = no finally) */
	sxu32 iEndCatchPc;/* ROOT C: inline PC just after the whole try/catch/finally (normal exit) */
	sxu32 iNextFinallyPc;/* ROOT C: iFinallyPc of the lexically-enclosing try-with-finally in the
					   * same function, or 0 — threads a return/break out through nested finallys */
	int iInCatch;   /* ROOT C: TRUE while a catch body of this try is running (finally still owed) */
	ph7_class_instance *pInflight;/* ROOT C: exception to bind at OP_CATCH / re-raise at END_FINALLY */
	VmFrame *pFrame; /* Frame that trigger the exception */
	sxu32 iLandingPc;/* Post-try landing pad (= OP_LOAD_EXCEPTION's iP2). Mirrors the
					  * exception frame's iExceptionJump but survives that frame's
					  * teardown, so an in-place catch can record where to resume. */
	void *pOwnerInstr;/* Bytecode array (VmInstr*) this try was compiled into. iLandingPc
					   * indexes THIS array; the resume only fires in the exec running it
					   * (distinguishes a mini-program from the body that shares its frame). */
	void *pOwnerStack; /* ...and the operand stack (ph7_value*) of the activation that
	                    * opened it: with pOwnerInstr, how the dispatch chain finds that
	                    * activation (VmReleaseAbandonedOperands); an OP_SPREAD that
	                    * moves the stack re-anchors it (VmGrowOperandStack). */
	sxi32 iErrSilence; /* '@' windows open at try entry (ph7_vm.nErrSilence) */
	sxi32 iErrSuppress;/* '@' suppression depth at try entry. A throw from inside `@expr`
	                    * unwinds past the ERR_CTRL that would have closed the window, so
	                    * the catch restores this snapshot instead of leaking the depth —
	                    * and a try/catch nested INSIDE an `@` still stays suppressed. */
	sxu32 nSelfDepth;/* pVm->aSelf depth when this try opened. php runs a catch and a
					   * finally in the scope of the body that DECLARED the try; this
					   * engine runs them at the THROW SITE, which can be several calls
					   * deeper, so the late-static-binding stack still carries the class
					   * of every call still open above the try. The handler parks that
					   * slice back to this depth, and `static::` / `new static` /
					   * get_called_class() inside it answer the try owner's called class
					   * the way php's do. */
	sxi32 iStackDepth;/* Operand-stack base (0-based TOS index = pTos-pStack, -1 when empty)
					   * captured when this try opened at OP_LOAD_EXCEPTION. Used only by
					   * Generator::throw() inject-at-yield to drain the abandoned
					   * (mid-expression) operand slots back to the try's base before
					   * landing at iLandingPc. */
	ph7_exception *pCompiled;/* BYTECODE stage 2b: NULL on the compiler-owned object; on a
					   * runtime ACTIVATION (clone pushed by OP_LOAD_EXCEPTION) this points
					   * at the compiled origin. Every activation of a lexical try carries
					   * its OWN mutable state (pFrame/iFinallyDone/iInCatch/pInflight/
					   * iStackDepth) — recursion levels no longer share one object, which
					   * ran every level's catch/finally against the deepest frame. */
};
/*
 * ROOT C: a pending non-local exit for an inline `finally` body. When control
 * enters a finally (normal fall-through, a caught/unmatched throw, or a return/
 * break/continue crossing the try), one of these is pushed onto pVm->aFinallyAction;
 * the finally's terminating OP_END_FINALLY pops it and dispatches accordingly. A
 * return/break/continue crossing several nested finallys keeps ONE record on the
 * stack and re-drives it through each finally via ph7_exception.iNextFinallyPc.
 */
#define PH7_FA_FALLTHROUGH 0  /* Resume at iNextPc (post-construct landing) */
#define PH7_FA_RETHROW     1  /* Re-raise pExc after the finally runs */
#define PH7_FA_RETURN      2  /* Return sRet from pTargetBody after the finally chain */
#define PH7_FA_JMP         3  /* Break/continue: resume at iNextPc after the finally chain */
#define PH7_FA_DRAIN       4  /* VmDrainFinally ran this finally on its own: end that run */
typedef struct VmFinallyAction VmFinallyAction;
struct VmFinallyAction
{
	int eKind;                    /* One of PH7_FA_* */
	sxu32 iNextPc;                /* FALLTHROUGH/JMP: pc (0-based) to resume at in this array */
	ph7_class_instance *pExc;     /* RETHROW: exception to re-raise (holds a ref) */
	ph7_value sRet;               /* RETURN: the value to return (owned) */
	int bHasRetVal;               /* RETURN: TRUE if sRet holds a real value (vs bare `return;`) */
	void *pTargetBody;            /* RETURN: VmFrame* the return materializes on */
	int nCross;                   /* trys still to cross through their finallys (-1 = unbounded,
	                               * for RETURN; a positive count bounds a break/continue to the
	                               * trys between it and its target loop) */
	void *pOwnerFrame;            /* RETHROW queued by VmThrowInline: the VmFrame whose finally
	                               * it ends -- a CALLER of the activation that threw, when the
	                               * throw came from a callee (see VmUnwindDiscardFinally) */
};
/* Forward reference */
typedef struct ph7_case_expr ph7_case_expr;
typedef struct ph7_switch ph7_switch;
/*
 * Each compiled case block in a swicth statement is compiled
 * and stored in an instance of the following structure.
 */
struct ph7_case_expr
{
	SySet aByteCode;   /* Compiled body of the case block */
	sxu32 nStart;      /* First instruction to execute */
};
/*
 * Each compiled switch statement is parsed out and stored
 * in an instance of the following structure.
 */
struct ph7_switch
{
	SySet aCaseExpr;  /* Compile case block */
	sxu32 nOut;       /* First instruction to execute after this statement */
	sxu32 nDefault;   /* First instruction to execute in the default block */
};
/*
 * Each arm of a PHP 8.0 match expression is compiled into
 * an instance of the following structure.
 */
typedef struct ph7_match_arm ph7_match_arm;
typedef struct ph7_match     ph7_match;
struct ph7_match_arm
{
	SySet aConds;   /* SySet of SySet (VmInstr) — one compiled bytecode block per condition value */
	SySet aResult;  /* Compiled bytecode of the arm's result expression */
	int   bDefault; /* 1 if this is the 'default' arm */
};
struct ph7_match
{
	SySet aArms;    /* SySet of ph7_match_arm */
};
/* Assertion flags */
#define PH7_ASSERT_DISABLE    0x01  /* Disable assertion */
#define PH7_ASSERT_WARNING    0x02  /* Deprecated in PHP 8: kept for constant compatibility only */
#define PH7_ASSERT_BAIL       0x04  /* Terminate execution on failed assertions */
#define PH7_ASSERT_QUIET_EVAL 0x08  /* Not used */
#define PH7_ASSERT_CALLBACK   0x10  /* Callback to call on failed assertions */
#define PH7_ASSERT_ZEND_OFF   0x20  /* zend.assertions < 1: assert() compiled out (php CLI default -1) */
#define PH7_ASSERT_ZEND_GONE  0x40  /* zend.assertions -1 itself: php's compiler emits no call at all,
                                     * only the constant true (0 keeps the call and skips it) */
/*
 * error_log() consumer function signature.
 * Refer to the [PH7_VM_CONFIG_ERR_LOG_HANDLER] configuration directive
 * for more information on how to register an error_log consumer().
 */
typedef void (*ProcErrLog)(const char *,int,const char *,const char *);
/*
 * An instance of the following structure hold the bytecode instructions
 * resulting from compiling a PHP script.
 * This structure contains the complete state of the virtual machine.
 */
/* In-flight magic-accessor guard entry (band A #3a; see vm.c helpers). */
typedef struct VmMagicGuard VmMagicGuard;
struct VmMagicGuard
{
	void *pThis;      /* instance identity */
	sxu32 nNameHash;  /* property-name hash (SyBinHash) */
	void *pScope;     /* a hook guard's property identity (VmHookScope): the declaring
	                   * class of a PRIVATE property, 0 otherwise and for every magic one */
	sxu8 cKind;       /* accessor kind: 'g' = __get */
};
/* Pending property write-back entry (PHP 8.4 hooks + magic ??=): a LIFO of
 * these (ph7_vm.aHookRmw) carries every write whose dispatch is deferred past
 * OP_MEMBER to a later opcode:
 *   VM_HOOK_PEND_RMW        — read-modify-write on a hooked property: OP_MEMBER
 *                             dispatched the get hook (or read the raw backing
 *                             store when set-only) into a fresh SCRATCH memobj
 *                             slot; the modify op (++/--/compound-assign)
 *                             mutates the scratch and its tail consumes the
 *                             entry (matched by kind + scratch index) to
 *                             dispatch the set hook with the computed value.
 *   VM_HOOK_PEND_COAL_HOOK  — `$o->p ??= v` on a hooked property: the entry is
 *                             consumed by the OP_NULLC_STORE at nPc (matched by
 *                             owner + pc) to dispatch the set hook.
 *   VM_HOOK_PEND_COAL_MAGIC — `$o->p ??= v` on a missing property whose class
 *                             declares __set: consumed the same way, dispatching
 *                             __set(sName, value).
 *   VM_HOOK_PEND_RMW_MAGIC  — read-modify-write on an OVERLOADED property
 *                             (`$o->n++`, `$o->n .= 'x'`): the same scratch-slot
 *                             rail as VM_HOOK_PEND_RMW, with __get having
 *                             provided the current value and __set(sName, value)
 *                             taking the computed one.
 *   VM_HOOK_PEND_RMW_DIM    — `$o[$k] op= v` on an ArrayAccess element (php's
 *                             ASSIGN_DIM_OP): offsetGet($k) provided the current
 *                             value and offsetSet($k, value) takes the computed
 *                             one. The KEY lives in its own reserved memobj,
 *                             whose index this kind keeps in nBackIdx.
 * The armed window is [nJmpPc, nPc]: an owner fetch outside it means the
 * statement was abandoned (a routed throw) or the ??= short-circuit jump was
 * taken — the entry is dropped, no set dispatch (php: the throw/skip discards
 * the write). LIFO order makes nested arms (a ??= RHS containing further
 * hooked stores or coalesce-assigns, a recursive re-entry through a cast
 * inside a modify op) nest correctly. Each entry owns one instance reference;
 * MAGIC entries own their name blob. */
#define VM_HOOK_PEND_RMW         0
#define VM_HOOK_PEND_COAL_HOOK   1
#define VM_HOOK_PEND_COAL_MAGIC  2
#define VM_HOOK_PEND_RMW_MAGIC   3
#define VM_HOOK_PEND_RMW_DIM     4
/* The SCRATCH-slot kinds: armed by the fetch (OP_MEMBER / OP_LOAD_IDX) and
 * consumed by the modify op's tail through VmHookRmwConsume, matched by the
 * scratch index the fetch left in pTos->nIdx. */
#define VM_HOOK_PEND_IS_RMW(iKind) \
	((iKind) == VM_HOOK_PEND_RMW || (iKind) == VM_HOOK_PEND_RMW_MAGIC \
	 || (iKind) == VM_HOOK_PEND_RMW_DIM)
typedef struct VmHookRmw VmHookRmw;
struct VmHookRmw
{
	sxu8 iKind;                 /* VM_HOOK_PEND_* */
	ph7_class_instance *pThis;  /* receiver (owns one reference while pending) */
	ph7_class_attr *pAttr;      /* hooked property (hook kinds; 0 for MAGIC) */
	sxu32 nBackIdx;             /* RMW_DIM: the reserved KEY slot; SXU32_HIGH otherwise */
	sxu32 nScratchIdx;          /* RMW: scratch slot the modify op operates on;
	                             * SXU32_HIGH for the coalesce kinds */
	SyBlob sName;               /* COAL_MAGIC: property name copy (entry-owned) */
	void *pOwnerStack;          /* arming activation's operand-stack base (identity;
	                             * a nested exec — even a recursive one over the same
	                             * bytecode — has a different base, so it never drops
	                             * an enclosing activation's pending entry) */
	void *pInstrs;              /* arming activation's bytecode array */
	sxu32 nJmpPc;               /* first pc of the armed window (RMW: == nPc;
	                             * coalesce: the OP_NULLC_JMP right after the arm) */
	sxu32 nPc;                  /* pc of the consuming op (RMW: the modify op;
	                             * coalesce: the OP_NULLC_STORE) */
};

/* A shared weak cell: one per weakly-referenced target instance. pObj nulls
 * when the target is released (the PH7_ClassInstanceRelease hook); nRef
 * counts the PHP-side handles (WeakReference objects, WeakMap entries). */
typedef struct VmWeakCell VmWeakCell;
struct VmWeakCell
{
	ph7_class_instance *pObj; /* target instance; 0 once dead */
	ph7_class_instance *pRef; /* the ONE WeakReference handed out for pObj, so
	                           * WeakReference::create($o) answers the same object
	                           * twice as php's does. NOT owned: the WeakReference's
	                           * own release nulls it. */
	sxu32 nRef;               /* PHP-side handle count */
};
/* The OPEN directory handle behind one DirectoryIterator (php's u.dir.dirp).
 * Registered per instance rather than in a property slot: a slot holding a C
 * pointer would be compared by `==` (php's two equal-positioned iterators are
 * equal) and COPIED by clone, and php's clone opens the directory again. The
 * class's xRelease closes it. */
typedef struct VmDirHandle VmDirHandle;
struct VmDirHandle
{
	const ph7_io_stream *pStream; /* device that opened it */
	void *pHandle;                /* its handle */
	ph7_class_instance *pThis;    /* the owning instance -- and the hash KEY's bytes,
	                               * which SyHashInsert borrows rather than copies */
};
/* One -d/-c php.ini directive queued for the INI chunk (name/value are
 * allocator-owned copies; see PH7_VM_CONFIG_INI_ENTRY). sFile/nLine are the
 * host's source for the refusal warning ("Unknown" plus a virtual line for
 * -d, the real path and line for a -c file) -- empty when the host never
 * supplied one, which silences the warning rather than misattributing it.
 * iStop is the scanner's stop condition, which is what dates that warning and
 * -- for the PH7_INI_STOP_SECTION* codes -- is the whole entry, an unclosed
 * `[` standing in the queue where a directive would be. */
typedef struct VmIniEntry VmIniEntry;
struct VmIniEntry
{
	SyString sName;
	SyString sValue;
	SyString sFile;
	sxu32 nLine;
	int iStop;           /* PH7_INI_STOP_*: how the host's scanner stopped on this one */
};
/*
 * One live php.ini directive. The table was an embedded-PHP array on a private
 * `__IniS` class; it is C now, seeded lazily on the first INI call from the static
 * defaults merged with the CLI's -d/-c queue (aIniCli).
 *
 * php exposes both a global_value and a local_value per directive: ini_set() moves
 * the local one, ini_restore() puts the global one back, and get_cfg_var() answers
 * the global one. Both blobs live on the VM allocator, so they are freed with it --
 * no release hook, exactly as aIniCli needs none.
 */
/*
 * The diagnostics of the last date parse — DateTime::getLastErrors()'s whole answer.
 *
 * php keeps one such record per request and both date classes read it, so this is a
 * VM field rather than the PHL-only `public static DateTime::$__dtLastErr` it used to
 * be. Every message is a static literal owned by the parser, so nothing here owns
 * memory and the record needs no release hook. The kept-vs-total split is php's:
 * `error_count` counts every error the scan raised, while the `errors` map holds one
 * entry per POSITION (a later error at a position php has already reported replaces
 * the message rather than adding a row).
 */
#define PH7_DT_MAX_WARN 3
#define PH7_DT_MAX_ERR  8
/* One diagnostic row. The message is always a static literal, so a row keeps
 * the pointer rather than the bytes. */
typedef struct phl_dt_diag_row phl_dt_diag_row;
struct phl_dt_diag_row
{
	int iPos;
	const char *zMsg;
};
typedef struct phl_dt_lasterr phl_dt_lasterr;
struct phl_dt_lasterr
{
	sxu8 bSet;                        /* 0 -> getLastErrors() answers php's `false` */
	int nWarn;                        /* warning_count (total) */
	int nWarnKept;                    /* rows in the warnings map */
	int aWarnPos[PH7_DT_MAX_WARN];
	const char *azWarn[PH7_DT_MAX_WARN];
	int nErr;                         /* error_count (total) */
	int nErrKept;                     /* rows in the errors map */
	/* php's scanner records an error and READS ON, so a string may carry one per
	 * byte of itself: the rows grow rather than fitting a fixed array. The blob
	 * holds nErrKept phl_dt_diag_row, allocated from the VM's own backend and
	 * released wholesale with it. */
	SyBlob sErr;
};
typedef struct VmIniSlot VmIniSlot;
struct VmIniSlot
{
	SyString sName;   /* static default name, or a VM-lifetime dup of a CLI name */
	sxi32 iAccess;    /* INI_USER|INI_PERDIR|INI_SYSTEM bitmask php reports */
	SyBlob sGlobal;   /* php's global_value */
	SyBlob sLocal;    /* php's local_value (what ini_get answers, modulo live wiring) */
	/* php's third state for a value: UNSET. A directive php declares with no
	 * default at all reports NULL rather than the empty string from every
	 * surface that shows the raw value, and the empty string IS a different
	 * value -- one a script can write. An empty blob cannot tell them apart, so
	 * the two flags do. */
	sxu8 bGlobalNull; /* the directive was declared with no value */
	sxu8 bLocalNull;  /* and nothing has written one since */
};
/* php's default spl_autoload_extensions() list: the `.inc` is tried FIRST,
 * which is what decides the answer when two files with the same base name
 * both declare the class. */
#define PH7_SPL_AUTOLOAD_EXT ".inc,.php"
/* How many nested '@' keep the level they began with; one deeper still silences,
 * and only gives nothing back at its end. */
#define PH7_ERR_SILENCE_SAVED 32
struct ph7_vm
{
	SyMemBackend sAllocator;	/* Memory backend */
#if defined(PH7_ENABLE_THREADS)
	SyMutex *pMutex;           /* Recursive mutex associated with VM. */
#endif
	ph7 *pEngine;               /* Interpreter that own this VM */
	SySet aByteCode;            /* Default bytecode container */
	SySet *pByteContainer;      /* Current bytecode container */
	VmFrame *pFrame;            /* Stack of active frames */
	SyPRNGCtx sPrng;            /* PRNG context (engine-internal, OS-seeded entropy) */
	SyMT19937Ctx sMt;           /* MT19937 backing rand()/mt_rand(); reset by srand()/mt_srand() */
	sxi32 mtSeeded;             /* TRUE once sMt holds a seed (lazy: first draw seeds from the OS CSPRNG, like PHP) */
	VmMemPool aMemObj;          /* Object allocation table (segmented) */
	SySet aLitObj;              /* Literals allocation table */
	ph7_value *aOps;            /* Operand stack */
	SyHash hClass;              /* Compiled classes container */
	SyHash hConstant;           /* Host-application and user defined constants container */
	SyHash hHostFunction;       /* Host-application installable functions */
	SySet *aDepAttr;            /* php's `#[\Deprecated]` on each deprecated internal name, one
	                             * set per aDeprecatedFunc[] row, built the first time Reflection
	                             * asks (PH7_VmDeprecatedAttrs); 0 until then */
	SyHash hFunction;           /* Compiled functions */
	SyHash hSuper;              /* Superglobals hashtable */
	sxu32 aSuperFirst[8];       /* Which FIRST BYTES any superglobal name starts with, as a
	                             * 256-bit set. Every variable access asks hSuper before the
	                             * frame -- php's rule, and the order cannot change -- and
	                             * that question hashed the whole name to answer "no" for the
	                             * ~9 names that are superglobals ($GLOBALS and the $_* set).
	                             * Two thirds of the engine's hash lookups on a real workload
	                             * were that miss. One bit test now settles it for a name that
	                             * cannot be one. */
	SyHash hPDO;                /* PDO installed drivers */
	SyBlob sConsumer;           /* Default VM consumer [i.e Redirect all VM output to this blob] */
	SyBlob sWorker;             /* General purpose working buffer */
	SySet aFiles;               /* Stack of processed files */
	SyBlob sHaltFiles;          /* The files whose compile found `__halt_compiler();`, each
	                             * path NUL-terminated: php's per-file
	                             * __COMPILER_HALT_OFFSET__, as Phar::webPhar() asks after it */
	SyBlob sReflectConstName;   /* Scratch for the `Class::MEMBER` name ReflectionParameter::
	                             * getDefaultValueConstantName() answers for a class-constant
	                             * default: the two halves live in separate literals, so the
	                             * joined text needs somewhere to live past the return. */
	SySet aIncFrame;            /* Stack of ACTIVE include/require/eval activations (VmIncFrame).
	                             * php shows each of them as a trace frame of its own -- the
	                             * `#N main.php(4): require()` between the included file's frames
	                             * and the caller's -- and nothing else in this engine records
	                             * one: an include shares its caller's variable scope, so it
	                             * pushes no VmFrame to be found later. */
	SySet aPaths;               /* Set of import paths */
	SySet aIncluded;            /* Set of included files */
	SySet aEvalFile;            /* Interned `<file>(<line>) : eval()'d code` unit names, one per
	                             * eval() SITE. A compiled function or class copies the name it
	                             * was declared in, so the text has to outlive the eval that
	                             * made it -- and an eval in a loop must not mint a fresh copy
	                             * every turn, since the site's file and line never change. */
	SySet aOB;                  /* Stackable output buffers */
	void *pUrlRw;               /* the URL rewriter's state (vm_builtin_ob.c), or 0 */
	SySet aResponseHeaders;     /* HTTP response headers (VmResponseHeader entries) */
	int iResponseStatus;        /* HTTP response status code (default 200) */
	int bHeadersSent;           /* TRUE once non-OB output has been emitted */
	int bProgramSentHeaders;    /* bHeadersSent as the program left it, before its shutdown
	                             * callbacks and the final buffer flush: php -S discards the
	                             * headers of a router that declines a request, so only what
	                             * the router's own run already sent goes out with them */
	int iPrecision;             /* the precision directive: significant digits a float is
	                             * converted to a string with (php's EG(precision)), -1 the
	                             * shortest round trip; default 14 */
	int iSerialPrecision;       /* serialize_precision: the same for var_dump, var_export,
	                             * serialize and json_encode; default -1 */
	int bContentTypeSet;        /* the script sent a Content-Type: no default one goes out */
	SyBlob sDefaultType;        /* scratch for PH7_VM_CONFIG_DEFAULT_CONTENT_TYPE's answer */
	SyBlob sSapiMimeType;       /* the FIRST Content-Type value the response was given (php's
	                             * SG(sapi_headers).mimetype: set once, in every SAPI, the CLI
	                             * included -- a later one or a header_remove() leaves it) */
	SyBlob sStatusLine;         /* the status line a script wrote with header("HTTP/..."), sent
	                             * as is; empty when the code alone decides the line */
	SyBlob sOutStartFile;       /* WHERE that first output went out: php names the file and the
	                             * line in four diagnostics ("output started at %s:%u", and the
	                             * session pair's "sent from %s on line %u") and hands them to
	                             * headers_sent()'s two by-ref out-params. Empty until output. */
	sxu32 nOutStartLine;        /* ... its line (0 while nothing has been emitted) */
	ph7_value sHeaderCb;        /* header_register_callback(): run once, as the headers go out */
	sxu8 bHeaderCb;             /* ...a callback is registered */
	sxu8 bHeaderCbRunning;      /* ...and is running: output it makes sends the headers but
	                             * keeps the origin the triggering output recorded */
	SyBlob sSessStartFile;      /* WHERE the active session was started: php's session-locked ini
	                             * diagnostic names it ("started from %s on line %u"). */
	sxu32 nSessStartLine;       /* ... its line */
	int bHttpContext;           /* TRUE when an HTTP request has been fed (server/CGI mode) */
	int bInlineTryCatch;        /* ROOT C: TRUE once the inline try/catch/finally VM handlers exist,
	                             * enabling the compiler to inline generator-body try/catch (so a
	                             * `yield` in a catch/finally suspends). Default 0 = legacy path. */
	int bRenderingUncaught;     /* TRUE while the uncaught-exception report is being rendered. That
	                             * report asks the exception for its own trace (getTraceAsString,
	                             * userland code), so anything that throws in there would re-enter
	                             * the renderer and recurse until the process dies — which is exactly
	                             * what a bad max-arity stamp did (18 GB before the OOM killer, 19 Jul
	                             * 2026). The guard makes the second entry fall back to the
	                             * synthesized trace instead of looping. */
	int bCompilingBuiltin;      /* TRUE while the embedded builtin PHP library chunks compile at VM
	                             * init: classes/functions defined then are stamped INTERNAL so
	                             * Reflection reports isInternal() like Zend does for C-level code. */
	int bRanUnits;              /* an include or eval() compiled and ran code in this run: the
	                            * functions, classes and constants it declared outlive
	                            * ph7_vm_reset(), so the VM cannot run the script again */
	int bAutoFileLoad;          /* the next include is an auto_prepend_file/auto_append_file:
	                            * php shows no trace frame for it (consumed on use) */
	sxu32 nReadFilterRefusals;  /* read filters that refused so far: an include whose read
	                            * one refused opened its file, and says only that it failed */
	sxu32 *pMethodLastRef;      /* consume-once: the next engine method dispatch writes here
	                            * the slot a by-reference return bound (&__get) */
	VmClassAttr *pReinitSpent;  /* the readonly slot a __clone() write just spent its one
	                            * re-initialization on: given back when the write fails */
	int bFromCallableString;    /* Closure::fromCallable() is resolving a 'C::m' STRING: php's
	                            * static lookup there sees no caller `$this` to route a
	                            * missing name to __call through */
	int bMainPhpOnly;           /* the main program was compiled PH7_PHP_ONLY (`phl -r`): php
	                            * runs no auto_prepend_file / auto_append_file around it */
	int iMainDefer;             /* 1: the main script is held in sMainDefer, uncompiled, because
	                            * an auto_prepend_file must RUN before it compiles (php compiles
	                            * each of its scripts just before running it); 2: it compiled at
	                            * exec. Such a VM cannot be reset and run again. */
	sxi32 iMainDeferFlags;      /* the compile flags the held main script was handed */
	int bCompilingMain;         /* the held main script is compiling at exec: top-level code is
	                            * the MAIN program's, not an include's */
	SyBlob sMainDefer;          /* the held main script's source (a copy: the host's buffer, a
	                            * file mapping, is gone by exec) */
	int bSyntaxCheck;           /* TRUE for a `phl -l` compile (PH7_SYNTAX_CHECK): the unit is only
	                             * ever PARSED, never run. A class declaration is then never
	                             * DEFERRED -- nothing autoloads here, so deferring would leave its
	                             * whole body unparsed and lint an unparsable file clean -- and the
	                             * refusals that only a resolved parent/interface/trait can answer
	                             * are not raised, because php binds inheritance at run time and
	                             * `php -l` does not report those either. */
	int bReflectBypass;         /* Consume-once: the next method OP_CALL skips the visibility
	                             * check (ReflectionMethod::invoke bypasses protection like PHP
	                             * 8.1+). Cleared by the check site; never survives past one call. */
	VmNativeCall *pNativeCall;  /* The INTERNAL functions and methods running right now,
	                             * newest first -- the frames php's trace carries for a
	                             * throw raised inside a C body. See VmNativeCall. */
	ph7_class_instance *pIterProtoThis; /* The receiver of a NATIVE iterator-protocol call
	                            * (foreach, yield from, the dual iterators, the
	                            * iterator_*() walks) while it is being dispatched: php
	                            * runs its internal get_iterator handlers there, not the
	                            * methods, and a native method that answers differently
	                            * for them consumes it at entry. 0 otherwise. */
	int bElideNativeCall;       /* Consume-once: the next internal call links its VmNativeCall
	                             * already elided. Armed only by PH7_VmCallIteratorMethod for
	                             * a Generator, whose methods the engine's own iteration drives
	                             * where php calls the generator's iterator handlers -- no call,
	                             * so no frame in php's trace. Saved and restored around that
	                             * one dispatch. */
	SyString *pNativeTraceName; /* Consume-once: the next OP_CALL's frame is VM_FRAME_NATIVE_TRACE,
	                             * reached for by this running INTERNAL function. Armed only by
	                             * the autoload loop, around each loader it calls. */
	SyString *pNativeFrameName; /* Consume-once: the next OP_CALL's frame was entered by this
	                             * INTERNAL function and so has no userland call site, even
	                             * though its argument BINDING still follows the caller. Armed
	                             * only by a call_user_func/_array php's compiler could not
	                             * elide (an unqualified one inside a namespace). */
	int bCallbackWeak;          /* Consume-once: the next OP_CALL is an INTERNAL function invoking a
	                             * userland callback (array_map, usort, an autoloader, a shutdown
	                             * function, Reflection's invoke, Closure::call), which php runs in
	                             * WEAK mode however strict the file that reached the builtin is —
	                             * there is no "calling file" at such a boundary. The two php
	                             * FORWARDS, call_user_func and call_user_func_array, do not set it:
	                             * they pass the caller's own mode on an argument map. Cleared at
	                             * the head of OP_CALL like the latches below. */
	int bHostDiscard;           /* The HOST (C) function now running was called from a statement
	                             * that throws its answer away. Set around the foreign-function
	                             * dispatch in OP_CALL from the instruction's bDiscard (a literal
	                             * function name, or a native METHOD), and read by php's two
	                             * callback FORWARDS, array_splice() and SQLite3::query() --
	                             * each a C function php also tells USED_RET() apart in. */
	int bDiscardCallback;       /* Consume-once: the next call dispatched through
	                             * PH7_VmCallUserFunction inherits that drop, which is how
	                             * `call_user_func('f');` warns for a #[\NoDiscard] `f` and
	                             * `array_map('f', $a);` does not (php special-cases the same two
	                             * names at compile time). Consumed at the head of OP_CALL. */
	int bDirectCallable;        /* Consume-once: the next PH7_VmCallUserFunctionWithMap is a
	                             * DIRECT `$cb()` of a "C::m" string or ['C','m'] pair, not a
	                             * callback. php binds a class-name callback to the caller's
	                             * compatible `$this`; the direct spelling calls through C. */
	int bForwardStatic;         /* Consume-once, armed by forward_static_call() and its _array
	                             * twin: a STATIC callable they dispatch keeps the caller's
	                             * called class as `static::` when that class descends from the
	                             * callable's (php's instanceof test), as a parent:: call would. */
	int bDynamicForward;        /* Consume-once, armed by the same two FORWARDS: the callback they
	                             * are about to dispatch is a call php's compiler could NOT fold
	                             * into a direct one, because the callable was not a literal
	                             * string (`call_user_func($n)`), so php runs it as a DYNAMIC call
	                             * (ZEND_INIT_USER_CALL). The folded shape,
	                             * `call_user_func('compact', 'a')`, is a plain direct call there
	                             * and leaves this clear. Read into PH7_CTX_CALL_DYNAMIC at the
	                             * head of OP_CALL and cleared with the latches above. */
	int bMagicDispatch;         /* Consume-once: the next method OP_CALL is the ENGINE reaching for
	                             * a magic method (PH7_VmCallMagicMethod), so the visibility check
	                             * lets a non-public one through — php only WARNS at such a
	                             * declaration and dispatches anyway. Set at the engine's own
	                             * dispatch sites only, so a call the USER wrote (including a
	                             * first-class `$o->__get(...)`, which reaches the same C
	                             * dispatcher) is still denied. Cleared at the head of OP_CALL. */
	int bClosureScreened;       /* Consume-once: the method call now being dispatched comes out of a
	                             * Closure whose callee was RESOLVED and screened when the closure was
	                             * BUILT (`$this->p(...)`, `Closure::fromCallable([$this,'p'])`,
	                             * ReflectionMethod::getClosure), so no site may re-decide its
	                             * visibility against the CALLER. php stores a resolved function +
	                             * scope in the Closure and never looks the name up again; PHL keeps a
	                             * name, so without this latch an escaped closure over a private method
	                             * died at the invocation php runs. Armed by VmClosureUnwrap, read by
	                             * the array-callable dispatch sites, cleared at the head of OP_CALL. */
	int bClosureTramp;          /* Consume-once: the pair now being dispatched comes out of a method
	                             * Closure over a name no method answered where it was built -- php's
	                             * call TRAMPOLINE (__callStatic unbound, the receiver's __call bound).
	                             * The pair's own rules would re-ask the CALLER: its `$this` for the
	                             * catch-all (or refuse a direct `$c()` as non-static), its scope for
	                             * a protected/private method of that name. Armed by VmClosureUnwrap, read by the pair dispatch
	                             * (PH7_VmCallUserFunctionWithMap), cleared with bClosureScreened. */
	int bClosureNoNamed;        /* Consume-once, same lifetime: the pair comes out of a
	                             * Closure::fromCallable() TRAMPOLINE over __call/__callStatic. php
	                             * builds that one as an internal function with no parameters and
	                             * no variadic, so a named argument is "Unknown named parameter"
	                             * before the catch-all runs; the `(...)` syntax's trampoline has a
	                             * `...$arguments` and packs it into $args instead. */
	char zDefTz[68];           /* date_default_timezone_set() identifier, stored verbatim like php
	                             * (default "UTC"; only UTC/GMT are accepted — no tz database) */
	sxu32 nDefTz;               /* zDefTz length in bytes */
	char zBootTz[68];           /* zDefTz as the VM was made ready (host -d included): what a
	                             * reused VM's next run starts from, as each php request does */
	sxu32 nBootTz;
	sxu8 bDefTzExplicit;        /* a script called date_default_timezone_set(). php latches on
	                             * that: a later ini_set('date.timezone') records the DIRECTIVE
	                             * and no longer moves the default. */
	phl_dt_lasterr sDtLastErr;  /* DateTime::getLastErrors()'s answer. Was a PHL-only
	                             * `public static $__dtLastErr` on DateTime, a property php has
	                             * no equivalent of; both date classes read this field now. */
	SySet aShutdown;            /* Stack of shutdown user callbacks */
	SySet aTick;                /* register_tick_function() callbacks (VmTickCB), in order */
	sxu32 nTickCount;           /* php's EG(ticks_count): ticks since the callbacks last ran */
	sxu32 nFiberSwitchBlock;    /* php's zend_fiber_switch_blocking: tick functions and signal
	                             * handlers running, during which no fiber may switch */
	sxu32 nTickNextId;          /* VmTickCB.nId of the next registration */
	int bFatalNoTrace;          /* the next PH7_VmFatalError prints no stack trace (a startup
	                             * E_ERROR that php raises from an ini update handler) */
	SySet aIniCli;              /* php.ini directives from the CLI (-d/-c): VmIniEntry copies,
	                             * merged into aIniTab when the directive table is seeded */
	SySet aIniTab;              /* The live directive table (VmIniSlot), sorted by name so
	                             * ini_get_all() needs no sort of its own */
	SySet aPersistSock;         /* PERSISTENT socket handles (VmPersistSock), keyed by the
	                             * address as the opener spelled it: php hands the SAME
	                             * resource back for a second pfsockopen() of one address */
	sxu8 bIniSeeded;            /* aIniTab has been built (lazily, on the first INI call) */
	int iPosixErr;              /* ext/posix's remembered errno: what
	                             * posix_get_last_error()/posix_errno() answer.
	                             * php keeps one per MODULE; per VM is the same
	                             * lifetime for a program and keeps two embedded
	                             * VMs apart. Nothing ever clears it -- a later
	                             * SUCCESS leaves the last failure standing,
	                             * which is php's own contract. */
	void *pSyslog;              /* ext/standard's syslog state (builtin_syslog.c owns the
	                             * shape): the prefix openlog() was given -- POSIX keeps the
	                             * POINTER, so it has to outlive the call -- and, on Windows,
	                             * the event-source handle a record is reported through.
	                             * Allocated on the first call, freed by PH7_SyslogVmRelease. */
	void *pPcntl;               /* ext/pcntl's per-VM state (builtin_pcntl.c owns the
	                             * shape): the handler each signal was last given, the
	                             * remembered errno and the async-dispatch flag. Allocated
	                             * lazily on the first call and freed by PH7_PcntlVmRelease,
	                             * which also puts every disposition this VM took over back
	                             * to SIG_DFL. */
	void *pGettext;             /* ext/gettext's per-VM state (builtin_gettext.c owns the
	                             * shape): the domain bindings, the current textdomain and
	                             * the catalog each domain last resolved. Allocated lazily
	                             * from sAllocator on the first call, and freed with it. */
	/* Session state. Was a private `__SessS` class with five static properties, which
	 * the INI subsystem had to reach into to live-wire session.name/session.save_path;
	 * both subsystems read these fields now, so neither depends on the other's shape. */
	sxi32 iSessStatus;          /* PHP_SESSION_NONE / _ACTIVE */
	SyBlob sSessId;             /* current session id ("" = none yet) */
	SyBlob sSessName;           /* cookie/session name (default "PHPSESSID") */
	SyBlob sSessPath;           /* save path ("" = not resolved yet -> sys_get_temp_dir()) */
	ph7_value sSessHandler;     /* session_set_save_handler(): the handler OBJECT, or the array
	                             * of callables the procedural form passes. NULL = the built-in
	                             * `files` store. */
	sxu8 bSessOpened;           /* a userland handler's open() has run for this session */
	sxu8 bSessParentOpen;       /* php's mod_user_is_open: SessionHandler::open() succeeded
	                             * and no SessionHandler::close() since */
	sxu8 bSessDefaultMod;       /* php's default_mod is set: session.save_handler changed at
	                             * run time, so SessionHandler has a store to delegate to */
	sxu8 bSessCloseAtExit;      /* session_register_shutdown() ran (session_set_save_handler()
	                             * calls it by default): php's shutdown write is then a
	                             * session_write_close() call, and its diagnostics say so */
	sxu8 bSessAtExit;           /* the request-shutdown write is running */
	void *pUnserShare;          /* ...and the decoder's (PH7_VmUnserShareBegin) */
	void *pSerializeOuter;      /* the serialize() in progress (vm_serialize.c's serialize_data):
	                            * a serialize() a Serializable's serialize() makes continues
	                            * its numbering, as php's shared var_hash does; __sleep() and
	                            * __serialize() clear it (php's serialize_lock) */
	void *pSerShare;            /* vm_serialize.c's shared back-reference state while a
	                             * session is encoded (PH7_VmSerShareBegin): php's one
	                             * var_hash across every session variable */
	sxu8 bSessVars;             /* php's IF_SESSION_VARS: a start has set up the session
	                             * variables (php_session_track_init) and no
	                             * session_destroy() has torn them down since */
	SyBlob sSessData;           /* the payload the store last handed back or was handed: what
	                             * session.lazy_write compares the next write against */
	char zLazyErr[512];         /* the Error a lazy initialization refused with (PH7_ClassInstanceLazyThrow) */
	const char *zLazyErrClass;  /* ...and its class: "TypeError" or "Error" */
	SyHash hLazy;               /* instance pointer bytes -> VmLazyRec* (a lazy ghost's initializer
	                             * and the defaults it restores; PH7_ClassInstanceRelease drops it) */
	SyHash hWeakCell;           /* instance pointer bytes -> VmWeakCell* (weak-reference registry;
	                             * PH7_ClassInstanceRelease kills matching cells on free) */
	SySet aWeakMap;             /* ph7_class_instance*: every WeakMap that has held an entry, NOT
	                             * owned (the class's xRelease drops it) -- how the cycle collector
	                             * finds the entries a key object holds alive */
	SyHash hDirHandle;          /* instance pointer bytes -> VmDirHandle* (the open DIR* behind a
	                             * DirectoryIterator; the class's xRelease closes and unregisters) */
	SySet aAutoload;            /* Stack of spl_autoload callbacks -- php's bucket array,
	                             * holes included (VmAutoloadCB.bHole) */
	sxu32 nAutoloadTable;       /* ...and that table's nTableSize (0 = not created: 8) */
	SyBlob sAutoloadExt;        /* spl_autoload_extensions(): the comma-separated list
	                             * spl_autoload() tries when it is handed none.
	                             * php's own default is ".inc,.php" and the ORDER is
	                             * observable -- it is what decides which of two files
	                             * with the same base name defines the class. */
	SyHash hAutoloadActive;     /* Classes currently being autoloaded (reentrancy guard) */
	SyHash hInternName;         /* Run-time variable names kept for the VM's life (PH7_VmInternName) */
	SyHash hTypedSlot;          /* memobj nIdx -> VmClassAttr* for every slot a store must be
	                             * FILTERED through: a declared TYPE to enforce, a native
	                             * class's write handler, or both (PH7_ATTR_STORE_FILTERED).
	                             * Registered and dropped through the two helpers below, which
	                             * are the only writers -- the predicate must not be spelled
	                             * out at a call site again. */
	unsigned char *pFilterBits; /* One BIT per memobj slot: is it in hTypedSlot? A store to a
	                             * property asks that on every write, and it is a hash of a
	                             * dense small INTEGER to hear "no" -- 9M of the engine's 225M
	                             * lookups on the ecosystem gate's phpcs step. The slot index
	                             * indexes this directly instead. Kept by the same two helpers
	                             * that own the table, so it cannot drift from it; a slot past
	                             * nFilterBits was never registered, which is the same answer. */
	sxu32 nFilterBits;          /* How many slots pFilterBits covers (0 = never allocated) */
	sxu8 bFilterBitsOff;        /* The bitmap could not be grown to cover a slot that IS
	                             * registered, so it can no longer answer for anything and
	                             * every question goes back to the table. Sticky, because a
	                             * fresh bitmap would be missing the bits of everything
	                             * registered before it. An allocation CAN fail here without
	                             * the box being out of memory -- a script's memory_limit is a
	                             * real ceiling since the 137th session -- and answering "not
	                             * filtered" there would silently skip a typed property's
	                             * type check, its readonly screen and a native write
	                             * handler. */
	sxu32 nNativeSetSlot;       /* How many of those slots carry a native WRITE HANDLER. Kept
	                             * by the same two helpers, and read by the in-place mutation
	                             * opcodes: `$i++` on an ordinary variable must not pay for a
	                             * hash lookup just because some class in the script declares a
	                             * typed property, and with no handler-backed slot alive there
	                             * is nothing for one to find. */
	SySet aException;           /* Stack of loaded exception */
	SySet aFinallyAction;       /* ROOT C: stack of VmFinallyAction — pending action (fallthrough /
	                             * rethrow / return / break-continue) for each inline finally in flight */
	ph7_class_instance *pPendingException; /* Exception deferred past a finally block */
	ph7_class_instance *pInflightException; /* Exception being unwound while a finally runs; a throw from
	                                         * that finally that escapes the finally chains it as $previous
	                                         * (PHP finally-supersede) */
	sxu32 nInflightExcBase;                 /* Exception-stack depth when the in-flight finally started; a throw
	                                         * is "leaving the finally" once the stack unwinds to/below this */
	/* The in-place-catch resume target (ROOT B). The four fields are ONE record and
	 * only mean anything together: a frame paired with another try's landing pad
	 * drains the operand stack to a foreign base and lands mid-statement. They are
	 * written, cleared, saved and restored only through VmSetResumeTarget /
	 * VmClearResumeTarget / VmSaveResumeTarget / VmRestoreResumeTarget — never one
	 * at a time. */
	struct VmExecLink *pExecLink; /* Innermost live dispatch invocation (see VmExecLink) */
	VmFrame *pResumeFrame;      /* Body frame whose in-place catch consumed the live throw */
	sxu32 iResumePc;            /* Its post-try landing pad (1-based, as iExceptionJump) */
	void *pResumeInstr;         /* Bytecode array the catching try lives in; resume only in that exec */
	sxi32 iResumeStackDepth;    /* Operand-stack base (0-based TOS index) of the catching try, recorded
	                             * with the resume target. Used only by Generator::throw() inject-at-yield
	                             * to drain abandoned mid-expression operands before landing at iResumePc. */
	sxi32 iResumeDrainDepth;    /* ...and the same base once VmRecordedResume has CONSUMED the target
	                             * (which clears iResumeStackDepth with the rest): what a resuming
	                             * exec drains its abandoned operands down to */
	/* ROOT C inline redirect: set by VmThrowException when a throw is caught by an INLINE
	 * try (generator body). The throw site checks the pair (pInlineInstr, pInlineFrame)
	 * against its own (aInstr, pEntryFrame), drains the operand stack to iInlineDrain, and
	 * jumps to iInlinePc; a mismatch means another activation owns it, so the throw
	 * propagates. The bytecode array alone is NOT identity: two live activations of the
	 * same function share it, so a generator whose sibling activation owned the try
	 * consumed the redirect and ran that try's finally against its OWN variables (twig's
	 * `Template::yieldBlock`, whose recursive delegation runs three activations of one
	 * method at once, read an unset `$level` there). The frame pins the activation, the
	 * same pairing VmRecordedResume and OP_LOAD_EXCEPTION's activation match already use.
	 * Separate from the ROOT B fields above (legacy path). */
	void *pInlineInstr;         /* Owner bytecode array of the catching inline try (0 = none) */
	void *pInlineFrame;         /* Body frame that owns that try (the activation's identity) */
	sxu32 iInlinePc;            /* 0-based target pc (iHandlerPc or iFinallyPc) */
	sxi32 iInlineDrain;         /* Operand-stack base to drain to before landing (0-based TOS idx) */
	SySet aShutClose;           /* io_private* of every OPEN stream whose close the script can
	                             * see -- a tmpfile() (closing deletes it) and a userland
	                             * wrapper's (stream_close) -- in open order; its close takes it
	                             * off, and the end of the run closes the rest, newest first */
	SySet aMagicGuard;          /* In-flight magic-accessor guard (php's property guard):
	                             * {instance, property-name hash, kind} entries pushed around a
	                             * __get dispatch so a self-recursive read of the same property
	                             * falls back to the undefined-property path instead of looping. */
	ph7_class_instance *pMagicSetThis; /* Pending __set receiver (band A #3b): OP_MEMBER detected a
	                             * plain store to a missing/inaccessible property whose class
	                             * declares __set; the VALUE only exists at the immediately-
	                             * following OP_STORE, which consumes this (with sMagicSetName)
	                             * and dispatches __set($name,$value). Holds a reference;
	                             * one-instruction lifetime by construction. */
	SyBlob sMagicSetName;       /* Pending __set property name (stable copy) */
	ph7_class_instance *pCallbackClosure; /* The Closure a CALLBACK dispatch (call_user_func, the
	                             * C API, __invoke, array_map...) unwrapped before its synthetic
	                             * OP_CALL: the frame that runs its function takes it as its
	                             * pClosureObj, as a direct `$f()` does -- Closure::getCurrent()
	                             * reads it. Borrowed; set only around that one dispatch. */
	sxu8 bCloneSharesStatics;   /* Set while Closure::call() makes its temporary copy: php's
	                             * call() runs the SAME closure under a new $this, so its
	                             * statics are the original's, where a clone's are copies
	                             * (PH7_VmClosureDupForClone). */
	VmFrame *pTraceSkipFrame;   /* A callee's frame the backtrace leaves out: OP_CALL pushes it
	                             * before binding, but php refuses a by-reference argument at
	                             * the call SITE, before the callee has a frame (see
	                             * PH7_VmThrowCallSiteError). Set only while that throw builds. */
	ph7_class_instance *pHookSetThis; /* Pending property-hook set receiver (PHP 8.4): OP_MEMBER
	                             * detected a plain store to a hooked property; the following
	                             * OP_STORE consumes this (with pHookSetAttr) and
	                             * dispatches __phl_hook_set_NAME — or throws the read-only
	                             * Error when the property has no set hook. Owns one instance
	                             * reference while armed. */
	ph7_class_attr *pHookSetAttr; /* Pending hook-set property (declared attr; name + flags) */
	VmClassAttr *pRefTargetAttr; /* Pending reference-store target (`$o->p =& $x`): OP_MEMBER tagged
	                             * PH7_MEMBER_REF_TARGET resolved the instance property slot and
	                             * stashed it here; the immediately-following member-marked
	                             * OP_STORE_REF rebinds it to alias the source variable's slot.
	                             * One-instruction lifetime by construction. */
	ph7_class_attr *pRefTargetStaticAttr; /* Same, for a static-property target (`self::$s =& $x`). */
	ph7_class_instance *pRefTargetThis;   /* Instance owning pRefTargetAttr; retained (iRef++) by
	                             * OP_MEMBER, released by the consuming OP_STORE_REF. */
	SySet aHookRmw;             /* Pending property-hook read-modify-write write-backs (LIFO;
	                             * VmHookRmw entries — see the struct above ph7_vm). */
	ph7_class_instance *pMagicCallThis; /* Pending __call receiver (band A #3b): OP_MEMBER hit a
	                             * missing (or inaccessible) method on a class declaring
	                             * __call/__callStatic and marked the callee slot
	                             * MEMOBJ_AUX_MAGICCALL; the packing body OP_CALL then runs
	                             * (VmMagicCallDispatch) consumes this + the class + the original
	                             * name. Holds a reference; NULL for __callStatic. */
	ph7_class *pMagicCallClass; /* Pending __call/__callStatic declaring class */
	ph7_class *pMagicCallLsb;   /* ...and its forwarded called class, or 0 (VmMagicCall.pLsb) */
	int bMagicCallHookStore;    /* ...and VmMagicCall.bHookStore */
	ph7_class *pConstEvalClass; /* Transient: class whose constant/property initializer bytecode is
	                             * being evaluated (VmLocalExec has no method frame, so self::/parent::
	                             * inside an initializer resolve through this fallback — consulted by
	                             * PH7_VmPeekDeclaringClass/PH7_VmPeekTopClass when no frame matches). */
	void *pConstEvalFrame;      /* The VmFrame that was current when an ON-DEMAND const initializer
	                             * eval began (VmLocalExec pushes no frame). While the current frame
	                             * still equals it, self::/parent:: resolve to pConstEvalClass even
	                             * though an outer method frame exists (e.g. Base::CONST accessed from
	                             * Sub::method() must NOT resolve self to Sub). A method call inside the
	                             * initializer pushes a new frame, so the marker no longer matches and
	                             * that method's own declaring class wins. NULL outside on-demand eval. */
	ph7_class *pFakeScope;      /* php's EG(fake_scope): the scope an internal write runs a property
	                             * store under (ReflectionProperty::setValue -- the reflected class). */
	void *pFakeScopeFrame;      /* The frame pFakeScope was set in. PH7_VmCallerScope answers the
	                             * fake scope only while this is still the current frame: user code
	                             * the store runs (a hook, __set) is a call, and php's
	                             * zend_call_function clears fake_scope for it. */
	sxi32 nConstEvalDepth;      /* Nesting depth of constant/enum-case initializer evaluations. A
	                             * cycle detected at an inner level (pConstCycleAttr) is thrown only
	                             * when depth returns to 0 — a throw INSIDE an initializer mini-exec
	                             * cannot be routed to a user catch (pre-existing engine restriction),
	                             * so the outermost, opcode-level evaluation raises it instead. */
	ph7_class_attr *pConstCycleAttr;  /* Self-referencing constant detected during evaluation */
	ph7_class *pConstCycleClass;      /* ...and the class it belongs to (for the Error message) */
	SyString sDeprecCalled;      /* A __call/__callStatic about to run: the method that was called */
	sxu8 bEntryNoLoc;            /* The user exception handler is being entered: its entry notice
	                              * (#[\Deprecated]) is "in Unknown on line 0" (one-shot) */
	sxu32 nDeprecArgLine;        /* While a #[\Deprecated] attribute's arguments evaluate: its line */
	sxu32 nDeprecAccessLine;     /* ...and the line of the access that asked for the notice */
	void *pDeprecatingConst;     /* The constant (ph7_class_attr or ph7_constant) whose #[\Deprecated] notice is being
	                              * built: its own arguments naming it do not warn again */
	ph7_class_attr *pConstRootAttr;   /* The constant the OUTERMOST evaluation runs: php reaches it
	                                   * without marking it visited (zend_update_class_constant), so
	                                   * one re-entry of it is a nested evaluation, not the cycle */
	sxi8 bConstRootAgain;             /* ...and that re-entry has happened */
	sxi8 bConstFetchVisits;           /* The access starting an evaluation is constant(): php's
	                                   * zend_get_class_constant_ex marks the constant visited
	                                   * as it fetches it, so its root has no re-entry left */
	const char *zConstRefCls;         /* The class as WRITTEN in the `X::C` reference being
	                                   * resolved (`self`, `Foo`), 0 for an object operand */
	sxu32 nConstRefCls;
	char zConstCycleCls[128];         /* ...copied where the cycle was found: php names it so */
	sxu32 nConstCycleCls;
	sxu32 nConstCycleLine;            /* ...and the line of that reference: php throws THERE */
	sxu8 bNoActiveFile;               /* ONE-SHOT: the next call is made by the engine with no PHP
	                                   * frame under it (VmNativeCall::bSiteless) */
	sxu8 bInUserInclude;              /* php's PG(in_user_include): a LOCAL userland wrapper's
	                                   * stream_open() is serving an include while allow_url_include
	                                   * is off, so a url wrapper it opens is refused as an include's */
	sxu8 bUwrapInclude;               /* the open PH7_StreamOpenHandle is making is an include's: a
	                                   * userland wrapper serving it is called from the include
	                                   * line, not from an internal function */
	sxu8 bUwrapUsePath;               /* ...and was asked to search the include_path: both are
	                                   * bits of stream_open()'s $options */
	sxu8 bUwrapResolved;              /* ...or opens a name its include_path already RESOLVED
	                                   * (PH7_VmIncludeWrapperResolve): STREAM_ASSUME_REALPATH
	                                   * (16384) then stands where USE_PATH would */
	sxu8 bUwrapOpened;                /* the userland stream_open() just made assigned a STRING to
	                                   * its &$opened_path -- php's name for what was opened,
	                                   * which an include registers the file under -- kept in */
	SyBlob sUwrapOpened;              /* ...this, for PH7_StreamOpenHandle to consume */
	sxu32 iUwrapOpenExtra;            /* more of those bits, set around the one open that asks for
	                                   * them: STREAM_MUST_SEEK (16), STREAM_WILL_CAST (32) */
	sxu8 bInShutClose;                /* the end of the run is closing the streams it still holds
	                                   * (PH7_StreamShutdownClose): php's resource shutdown */
	sxu32 nCbScreen;                  /* > 0 while a callback ARGUMENT is screened: php's
	                                   * zend_is_callable_ex is one pass, PHL's screen asks twice
	                                   * (the deprecation, then the reason), so a class the
	                                   * autoloader failed to load in it is not asked for again */
	char zCbMiss[128];                /* ...that class, lower-cased */
	sxu32 nCbMiss;
	SyBlob sMagicCallName;      /* Pending original method name (stable copy) */
	ph7_user_func *pMagicCallFunc; /* The __call/__callStatic packing body's function record, built on
	                             * first use (PH7_VmMagicCallFunc) and NOT registered in
	                             * hHostFunction: OP_CALL points straight at it, so the dispatch has
	                             * no PHP-visible name to reach it by. */
	ph7_class_instance *pHeldExc; /* an exception php leaves PENDING while an internal
	                             * function's C body carries on (PH7_VmHoldException):
	                             * thrown when that call returns, and until then no user
	                             * error handler runs. One reference. */
	const VmNativeCall *pHeldCall; /* ...the call whose door throws it: an IDENTITY, never
	                             * dereferenced (a record may sit on a stack long gone) */
	sxu8 bAttrCtorCall;         /* ReflectionAttribute::newInstance() calling the attribute's
	                             * constructor: php runs it AS IF from the attribute's own
	                             * declaration (its file's strict mode, its line), so it is
	                             * no internal callback (VmCallClassMethodWithMap) */
	const VmNativeCall *pHandlerThrew; /* the internal call whose diagnostic's user error
	                             * handler THREW: php's exception is pending until that call
	                             * returns, so no handler runs for the rest of it (an
	                             * identity too; its door clears it) */
	sxi32 nBoundaryRc;          /* C-boundary parked throw status (0 / PH7_EXCEPTION / PH7_ABORT).
	                             * Set by VmBoundaryPark when a PHP callee invoked from a C site
	                             * (magic method, cast hook, __destruct, user callback) raised and
	                             * that C site has no status channel to route it. Consumed once per
	                             * dispatch at the executor's fetch point (and cleared wherever the
	                             * same in-flight throw is landed via VmRecordedResume or the inline
	                             * redirect), so a swallowed throw outlives at most the C remainder
	                             * of one opcode instead of silently resuming execution. */
	VmClassObligeSet *pSettling; /* The obligation sets settling right now, innermost first: php's
	                            * NEARLY LINKED classes, which a variance check reached through
	                            * their autoloads may see and nothing else may. */
	sxu32 nThrowFence;          /* 0, or 1 + the exception-stack depth whose handlers a throw may
	                             * not reach: set around a user callback whose exception php
	                             * leaves PENDING for the C door that called it (which wraps it as
	                             * a TypeError's previous). A throw finding no handler above the
	                             * fence stops there instead of running an outer catch in place,
	                             * parking its instance in pFencedExc (VmThrowException). */
	ph7_class_instance *pFencedExc; /* The instance that stopped at nThrowFence (one reference) */
	ph7_class_instance *pHeldStoreExc; /* An exception a value LOAD's warning raised, held for the
	                                    * adjacent named STORE to raise once it has written (one reference) */
	int bReturnTypeFence;       /* A return value is being checked against its declared type: a
	                             * `callable` arm raises its scope deprecation behind the fence */
	ph7_class_instance *pReturnTypeExc; /* ...and the exception the handler threw there, the
	                             * $previous of the return TypeError (one reference) */
	SySet aIOstream;            /* Installed IO stream container */
	/* Devices a script has taken OUT of service with stream_wrapper_unregister().
	 * Held as DEVICE pointers rather than names, so a userland wrapper registered
	 * over an unregistered built-in coexists with it in the list above and is the
	 * one the lookup finds. */
	SySet aSuppressedIo;
	const ph7_io_stream *pDefStream; /* Default IO stream [i.e: typically this is the 'file://' stream] */
	ph7_value sExec;           /* Compiled script return value [Can be extracted via the PH7_VM_CONFIG_EXEC_VALUE directive]*/
	ph7_value sExceptionCB;    /* ACTIVE set_exception_handler() handler */
	ph7_value sErrCB;          /* ACTIVE set_error_handler() handler */
	sxi64 iErrCBLevels;        /* sErrCB's $error_levels mask: a handler is only called for the
	                            * levels it was REGISTERED for, and every other one falls
	                            * through to the engine's own reporting. Read at full width --
	                            * php ANDs a zend_long, so 2^32+1024 still selects
	                            * E_USER_NOTICE. */
	SySet aExceptionCBSaved;   /* VmHandlerSlot stack underneath sExceptionCB */
	SySet aErrCBSaved;         /* VmHandlerSlot stack underneath sErrCB */
	void *pStdin;              /* STDIN IO stream */
	void *pStdout;             /* STDOUT IO stream */
	void *pStderr;             /* STDERR IO stream */
	int bErrReport;            /* TRUE to report all runtime Error/Warning/Notice */
	int iDisplayErrors;        /* display_errors ini DESTINATION, not a gate: OFF emits no
	                            * DISPLAY copy, STDOUT emits `\nWarning: msg in F on line N`
	                            * to the program output stream, STDERR emits the same sentence
	                            * WITHOUT the leading blank line to the error stream, outside
	                            * the output layer. php CLI default: off.
	                            * See PH7_VmDisplayErrorsMode() for the value table. */
	int bHtmlErrors;           /* html_errors: the DISPLAY copy is php's HTML one */
	sxu8 bShortTagOff;         /* short_open_tag off: a bare `<?` opens no PHP (0 = php's default, on) */
	int bLogErrors;            /* log_errors ini gate: TRUE emits the LOG copy of a runtime
	                            * diagnostic (`PHP Warning:  msg in F on line N`) to the error
	                            * stream (stderr via sVmErrConsumer). php CLI default: on. */
	sxu32 nMaxMemLimit;        /* `max_memory_limit` in bytes, 0 = none: the ceiling memory_limit
	                            * is clamped to (PH7_VmApplyMemoryLimit), set at startup only */
	SyBlob sMaxMemLimit;       /* ...and its value as written, which a clamped memory_limit reads */
	int bMemClamped;           /* the last memory_limit applied was clamped to the maximum */
	int bMemStartupRefused;    /* a startup memory_limit was refused: the directive keeps its default */
	SyBlob sOpenBasedir;       /* `open_basedir`: the allowed directories, NUL-terminated
	                            * (empty: no restriction). See PH7_VmBasedirAllows(). */
	int nBasedirOff;           /* >0 while the engine opens a file of its OWN (a temporary
	                            * file php makes with open(2), past the stream layer) */
	SyBlob aStatCacheKey[2];   /* php's stat cache, as far as PHL keeps one: the userland
	                            * wrapper path last stat'ed [0] and lstat'ed [1] ... */
	ph7_int64 aStatCache[2][13];/* ... what url_stat() answered for it ... */
	sxu32 aStatCacheEpoch[2];  /* ... and PH7_VfsStatEpoch() then (0 = empty) */
	SyBlob sBasedirName;       /* the include_path candidate open_basedir refused: php
	                            * RESOLVES before it opens, and its failure names that */
	const char *zBasedirTail;  /* ...for the open that was handed this name */
	SyBlob sErrLogPath;        /* `error_log` ini destination: the file every LOG copy and
	                            * error_log()'s configured-logger types are appended to,
	                            * timestamped. EMPTY means unset, which is php's SAPI logger
	                            * -- the error stream. A path that will not open falls back
	                            * to that stream too, exactly as php's logger does. */
	int bGcEnabled;            /* gc_enable()/gc_disable(): whether the cycle collector may
	                            * buffer a possible root at all. Off means PHL frees by
	                            * reference count alone, which strands every cycle. */
	SySet aGcRoot;             /* Possible cycle roots: a container whose refcount dropped
	                            * without reaching zero. See vm_gc.c */
	SySet aGcWork;             /* Traversal worklist (VM-owned so a collection allocates
	                            * nothing per run) */
	SySet aGcAux;              /* ...and the one scan_black runs on, since it is entered
	                            * mid-drain of the primary */
	SySet aGcDead;             /* What the collect phase proved garbage */
	sxu8 bGcWanted;            /* The root buffer filled: collect at the next fetch point */
	sxu8 bGcRunning;           /* A collection is in flight; nothing may buffer or re-enter */
	SySet aDeadClosure;        /* Run-time closures whose last holder went: freed at the VM's
	                            * next fetch point rather than on the spot, because the drop
	                            * happens in the middle of a dispatch that is still about to
	                            * look the function up. See PH7_VmPurgeDeadClosures. */
	sxu8 bClosurePurge;        /* ...and whether that list has anything on it */
	void *pUnitChunk;          /* The top-level chunk of the eval()/include compiling now (0: none) */
	sxu32 nUnitSerial;         /* ...its serial, and the last one handed out: a unit's chunk is a
	                            * stack array, so its ADDRESS repeats from one unit to the next */
	sxu32 nUnitSerialNext;
	SySet aListSrcFree;        /* Destructuring-source names (interned char *) no live code uses
	                            * any more: a compile takes one before minting a new one, so a
	                            * unit compiled again does not add a name per nested list */
	SySet aAnonTpl;            /* Anonymous-function templates whose declaring container is
	                            * still alive (ph7_vm_func *): a unit's end and a template's
	                            * free orphan the ones declared in them (PH7_VmAnonTplUnitEnd) */
	sxu32 nGcThreshold;        /* Buffered roots that trigger a collection; adaptive (vm_gc.c) */
	sxu32 nGcRuns;             /* Collections run, for gc_status() */
	sxu32 nGcCollected;        /* Containers freed by them, for gc_status() */
	sxi32 iErrMask;      /* error_reporting() level. PH7 collapsed it to the bErrReport
	                      * boolean, so E_ALL & ~E_DEPRECATED still printed every
	                      * deprecation — any non-zero level meant "report all". */
	int bErrMaskSet;     /* Has anybody SAID what the level is? The main script's own
	                      * compile runs inside ph7_compile_file, which is what CREATES
	                      * the VM, so a diagnostic raised there is older than the host's
	                      * first ph7_vm_config() call and iErrMask is still zero — which
	                      * a compile diagnostic must not read as `error_reporting(0)`.
	                      * Set by every door that writes iErrMask, never cleared. */
	int nRecursionDepth;       /* Current PHP call depth (OP_CALL frames only) */
	int nErrSuppress;          /* '@' error-control depth: >0 means the diagnostics raised
	                            * while evaluating the suppressed expression are not printed
	                            * (a user error handler is still invoked, as in php). Nests. */
	int nErrSilence;           /* '@' WINDOWS open: what nErrSuppress counts until a fuller
	                            * level set inside one ends its muting -- the window itself
	                            * still ends where php's does, and gives its level back */
	sxi32 aErrSilenceSaved[PH7_ERR_SILENCE_SAVED]; /* the level each open '@' began
	                            * with, by window: what its end gives back (see
	                            * PH7_VmErrSilenceUnwind) */
	void *pUnserializeOuter;   /* the unserialize() parse in progress (vm_serialize.c's
	                            * unserialize_data), whose allowed_classes and max_depth a
	                            * nested reader -- a Serializable payload's -- inherits */
	sxi32 rcUwrapUnwound;      /* the status of the last userland-wrapper method that
	                            * THREW (or exited) -- the stream layer turns it into a
	                            * plain failure, so a door that must not raise over the
	                            * wrapper's own throw zeroes this before and reads it after */
	SyBlob *pEhThrow;          /* php's EH_THROW: while set, a WARNING-class diagnostic is
	                            * neither handed to a handler nor reported -- the first one
	                            * is kept here (NUL-terminated) for the door that set it to
	                            * throw, and the rest are dropped. */
	int nMaxDepth;             /* Maximum PHP call depth; 0 == unbounded (the host
	                            * default: PHP frames are heap-bound since the
	                            * iterative executor, so recursion is limited by
	                            * memory like the main PHP engine). Embedders opt in
	                            * via PH7_VM_CONFIG_RECURSION_DEPTH. */
	int nVmExecDepth;          /* Live native VmByteCodeExec activations (C-stack guard;
	                            * see the VmByteCodeExec wrapper in vm.c) */
	int nMaxNativeDepth;       /* Maximum native VmByteCodeExec nesting (mini-programs,
	                            * C->PHP callbacks, ctx start/resume, eval/include) —
	                            * what actually protects the C stack now that PHP
	                            * recursion is iterative. Platform-sized default,
	                            * PH7_VM_CONFIG_NATIVE_DEPTH overrides. */
	void *pIdleCallFrames;     /* Freelist of VmCallFrame nodes (BYTECODE stage 2):
	                            * fixed-size, strictly LIFO per invocation — reusing
	                            * them skips a pool alloc/free round-trip per PHP
	                            * call (the measured trampoline overhead). Backing
	                            * memory is allocator-owned; freed wholesale. */
	/* Freelists of recycled operand-stack buffers (BYTECODE stage 7): a returning PHP
	 * call recycles its (tight-sized) operand stack here instead of freeing it, so a
	 * same-size call reuses it -- skipping the buffer alloc AND the per-slot init.
	 * Bounded by an entry count AND a total-slot budget; buffers are plain allocator
	 * blocks so cold/suspend/abort paths can still raw-free them.
	 *
	 * KEYED BY SIZE, because only an EXACT size is reusable. One list held every
	 * parked buffer and every call walked it looking for its own size: with the cap
	 * at 256 buffers that walk was 2.2% of a phpcs run, spent almost entirely on
	 * sizes the caller was never going to take. The size picks the chain now, so a
	 * call compares against the handful of buffers whose size ends in the same six
	 * bits instead of against all of them. */
	void *apIdleOperandStack[PH7_STACK_POOL_BUCKETS];
	int nIdleOperandStacks;    /* Buffers parked across every chain (cap: VM_STACK_POOL_MAX) */
	sxu32 nIdleOperandSlots;   /* Slots parked across those buffers. The pool's real cost is
	                            * memory, not entries, so this -- not the entry count alone --
	                            * is what bounds it (VM_STACK_POOL_SLOTS). */
	void *pIdleStackNodes;     /* Freelist of spare VmIdleStack nodes (BYTECODE stage 7b):
	                            * reused across recycle/reuse cycles so a parked buffer's
	                            * wrapper node isn't pool-alloc/freed per call (mirrors
	                            * pIdleCallFrames). Allocator-owned; freed wholesale. */
	int nObDepth;              /* Output handlers currently running (0 outside one) */
	sxu32 nObActive;           /* 1-based index of the buffer whose handler is running
	                            * (0 outside one). php truncates the ob stack at that
	                            * buffer for the duration: ob_get_level()/contents()/
	                            * length()/list_handlers() answer for IT, not for
	                            * whatever is stacked above it. */
	int bConstEnum;            /* Expanding constants to DESCRIBE them
	                            * (get_defined_constants): php reports a deprecated
	                            * constant when it is READ, and listing the table is
	                            * not a read. */
	int bObRefused;            /* An ob call refused from inside a handler ended the
	                            * request: that operation delivers nothing more. */
	int bObDeactivated;        /* ...and php's php_output_deactivate() went with it: the
	                            * VM writes straight to the client from then on, and no
	                            * buffer's handler runs again, at shutdown or after */
	int bObRaising;            /* The "producing output" deprecation is being raised: its
	                            * handler is still running in php's eyes, so whatever the
	                            * display or a user error handler prints marks the buffer
	                            * it lands in (VmObSink). */
	VmFrame *pObFrame;         /* Frame that CALLED the running output handler. The
	                            * handler's own body runs in a deeper frame, so
	                            * `nObDepth > 0 && pFrame != pObFrame` is "we are
	                            * inside the handler" — and it stays false for the
	                            * in-place catch PHL runs, in the caller's frame,
	                            * when the handler throws. */
	int nExceptDepth;          /* Exception depth */
	int nExcCtorDepth;         /* Engine-raised throws whose exception __construct is running
	                            * (VmExcCtorEnter): caps the self-feeding case where building
	                            * an exception throws again. */
	struct {
		void *pFrame;           /* the frame current when the evaluation began */
		SyString *pFile;        /* ...and the file and line of the access there */
		sxu32 nLine;
		void *pNat;             /* ...and the internal call running then (`constant()`): the
		                         * pseudo-frame is INNER to it */
		SyString *pInitFile;    /* the file the initializer was written in (0 = unknown) */
	} aConstExprSite[8];       /* The class initializers being evaluated right now that php
	                            * gives a `[constant expression]()` trace frame of their own:
	                            * every one but a lone constant reference (innermost last) */
	sxu32 nConstExprSite;
	sxu32 nLazyInitLine;       /* While a LAZY class initializer runs (a static property's
	                            * deferred default, a class constant's on-demand evaluation):
	                            * the line of the ACCESS that triggered it. A Throwable born
	                            * in the initializer's OWN bytecode is stamped with THIS line
	                            * rather than the initializer's, because that is where php
	                            * evaluates the expression. 0 = not in one, or the access site
	                            * was internal (prelude) code whose line means nothing in the
	                            * file the stamp names. See PH7_VmStampThrowableSite. */
	ph7_value *pBindArgs;      /* While OP_CALL binds a user function's arguments: the ACTUALS
	                            * on the operand stack, nBindArgs of them, and the callee's
	                            * frame (pBindFrame). A trace taken then -- an argument's
	                            * TypeError -- lists them where the frame's slots are not
	                            * installed yet; php sent them all before its RECV checks. */
	sxu32 nBindArgs;
	sxu32 nBindAt;             /* ...and the argument being checked: those before it are
	                            * already moved into the frame's slots */
	void *pBindFrame;
	ph7_value **apBindArgv;    /* ...the same actuals as a pointer vector, for a frame bound
	                            * from one (a generator's or a fiber's): read instead of
	                            * pBindArgs, which is 0 then */
	const SyString *aBindName; /* ...and, for a call naming a parameter, a name per entry of
	                            * apBindArgv (empty for a positional one): the vector is the
	                            * whole frame then, slots and all */
	ph7_hashmap *pBindVariadic;/* ...and a variadic tail collected so far: the actuals at and
	                            * past the variadic formal that nBindAt passed are in it, no
	                            * longer on the stack (0 when they still are) */
	sxu32 nArgSiteLine;        /* ONE-SHOT site for the next Throwable stamped: an argument
	                            * refusal is raised inside the callee, on the refused
	                            * parameter's declaration line and in the callee's file, even
	                            * where the binder runs before the callee's frame exists (a
	                            * fiber body, a generator). Set by VmArgSiteArm, cleared by
	                            * the stamp that consumes it and by the thrower after. */
	const SyString *pArgSiteFile; /* ...and that file; 0 or empty = the stamp's own answer */
	sxi32 nLazyInitDepth;      /* nVmExecDepth of that initializer's own activation. The
	                            * override applies at THIS depth only: anything the
	                            * initializer manages to call — an autoloader, a nested
	                            * constant's evaluation — runs its own lines and keeps them. */
	int nMuteThrow;            /* > 0 while an initializer runs MUTED (VmEvalDefaultMuted): an
	                            * uncaught throw runs no exception handler, prints no report and
	                            * leaves iExitStatus alone, because php has not reached that code
	                            * yet. Depth-counted (an initializer can mount another class). */
	int nSpeculative;          /* > 0 while a program is run only to LOOK at the value it would
	                            * produce (PH7_VmEvalConstExpr, which renders a parameter default
	                            * for a declaration message). php's own compiler folds such an
	                            * expression and gives up the moment evaluating it raises
	                            * ANYTHING, so nothing raised here may be observable: no user
	                            * error handler runs, no error_get_last() record is written and
	                            * nothing is printed. Depth-counted like nMuteThrow, which mutes
	                            * the THROW half of the same window. */
	sxu32 nSpecDiag;           /* Diagnostics dropped by nSpeculative, monotonic. A speculative
	                            * evaluation that moved this counter is one php would not have
	                            * folded, so its caller renders php's `<expression>` instead. */
	int closure_cnt;           /* Loaded closures counter */
	int json_rc;               /* JSON return status [refer to json_encode()/json_decode()]*/
	sxi32 iLcgS1;              /* php's combined LCG, the generator behind uniqid()'s $more_entropy
	                            * tail (and php's own lcg_value()). Two L'Ecuyer streams whose
	                            * DIFFERENCE is the answer; seeded lazily from the clock and the
	                            * engine's own entropy, once per VM, the way php seeds its pair
	                            * once per process. */
	sxi32 iLcgS2;
	int bLcgSeeded;            /* ...and whether that has happened yet */
	sxu32 nNextObjId;          /* Next object handle id never handed out (reset to 1 per exec
	                            * so a reused VM looks like a fresh process). See ph7_class_instance.nObjId */
	sxu32 nEnumCaseSeq;        /* Enum case objects made so far (ph7_class_instance.nEnumOrd) */
	sxu32 nTakenObjId;         /* A handle the next PH7_VmTakeObjHandle answers with instead of
	                            * taking one (0: none) -- a `new` hands over its reserved one */
	SySet aMainCvSrc;          /* VmCvSrc: the MAIN script's variable names as its parser met them
	                            * (PH7_GenNoteCvName outside any function) -- php attaches them all
	                            * to the global symbol table before the script runs, so they hold
	                            * their places in $GLOBALS ahead of anything created later */
	SyHash hMainCvRank;        /* name -> 1 + its place among aMainCvSrc (VmGlobalsPlaceCv) */
	sxu8 bMainCvRanked;        /* hMainCvRank has been built */
	sxu32 nGlobalsHead;        /* $GLOBALS entries PH7_VmArrangeGlobals left at the front */
	SySet aFreeObjId;          /* sxu32: handles of freed objects, the LAST freed on top -- php's
	                            * object-store free list, which a new object takes from first */
	SySet aNewObjId;           /* VmNewObjId: handles a `new`'s screen pass took for the object its
	                            * real pass will create, innermost on top (see VmExecOpNew) */
	ProcErrLog xErrLog;        /* error_log() consumer [refer to PH7_VM_CONFIG_ERR_LOG_HANDLER] */
	sxu32 nOutputLen;          /* Total number of generated output */
	ph7_output_consumer sVmConsumer; /* Registered output consumer callback */
	ph7_output_consumer sVmErrConsumer; /* Diagnostics (stderr) consumer [PH7_VM_CONFIG_ERR_STREAM].
	                            * When xConsumer is 0 the log copy falls back to sVmConsumer so
	                            * embedders that never wire a stderr stream still see diagnostics. */
	int iAssertFlags;          /* Assertion flags */
	ph7_value sAssertCallback; /* Callback to call on failed assertions */
	void **apRefObj;           /* Reference WORD per memory-object slot, INDEXED BY SLOT:
	                            * apRefObj[nIdx] describes the holders of aMemObj[nIdx], or
	                            * is 0 when nothing has ever been registered against it. A
	                            * slot index is already a dense small integer, so hashing it
	                            * bought nothing and cost a rehash of every record each time
	                            * the table doubled. See VM_REF_TAG_* for what a word says --
	                            * nearly every slot's answer fits in the word itself and
	                            * allocates no record at all. */
	sxu32 nRefSize;            /* apRefObj[] length, in slots */
	sxu32 nRefUsed;            /* Cells currently filled (a word or a record) */
	SySet aSelf;               /* 'self' stack used for static member access [i.e: self::MyConstant] */
	ph7_hashmap *pGlobal;      /* $GLOBALS hashmap */
	sxu32 nGlobalIdx;          /* $GLOBALS index */
	SySet aCallSite;           /* VmCallSite -- one per PH7_OP_CALL site that has run, holding
	                            * the function-table entry its callee name resolved to. Indexed
	                            * by VmInstr.nSite - 1, and claimed only by a site that actually
	                            * executes. */
	SySet aUnitDecl;           /* VmUnitDecl -- what the eval()/include compiles in flight have
	                            * installed, so a unit that fails to compile can take its own
	                            * declarations back out (VmEvalChunk). Logged only while
	                            * bUnitDecl is set: never the main script, never at run time. */
	int bUnitDecl;             /* 1 while VmEvalChunk is compiling a unit */
	SySet aHiddenClass;        /* ph7_class* -- the PH7_CLASS_LATEBIND classes the compiles in flight
	                            * have linked, hidden when their unit finishes (PH7_VmHideClasses). */
	SyHash hCallName;          /* The callee names aCallSite records point at, interned. 43,375
	                            * call sites execute on the ecosystem gate's phpcs step and they
	                            * spell only a few thousand distinct names between them, so a
	                            * copy per SITE was 2.8 MB where a copy per NAME is a fifth of
	                            * one -- and the shared copy is the one already in cache when
	                            * the next site checks its own record. Keyed by the name BYTES
	                            * (case-sensitively: a site spells its callee the same way every
	                            * time), and the entry's key IS the interned copy. */
	sxu32 nFreeCallSite;       /* Head of aCallSite's free list (index + 1, 0 = empty). An
	                            * eval()/include compiles into a bytecode container that is
	                            * RELEASED when the chunk finishes, so the records its call
	                            * sites claimed go back here -- without it, `while(1) eval(...)`
	                            * would grow aCallSite for ever. */
	sxu32 nCallableGen;        /* Bumped whenever the set of things a NAME can call changes --
	                            * a function, a class or a host function installed or removed.
	                            * PH7_OP_CALL_INIT stamps a call site it has screened with the
	                            * generation it screened at, so a site whose callee is a
	                            * compile-time constant asks the question once per generation
	                            * instead of once per call. Starts at 1: 0 is 'never screened'. */
	sxu32 nRunGen;             /* Bumped by every PH7_VmReset: which run of a reused VM
	                            * installed a constant (ph7_constant.nRunGen) */
	sxu32 nConstGen;           /* The same idea for the CONSTANT table: bumped whenever a name
	                            * is installed in or removed from hConstant. A PH7_OP_LOADC
	                            * site's answer can only change then -- both the constant it
	                            * resolved to and, for a namespaced site, WHICH of its two
	                            * candidate names won -- so a site stamped with this generation
	                            * skips the lookups. Starts at 1: 0 is 'never resolved'. */
	sxu32 nCurLine;            /* Line of the instruction currently executing (0 outside the
	                            * dispatch loop). Every runtime diagnostic, debug_backtrace()
	                            * and Throwable reads its line from here. */
	sxu8 bCurStrict;           /* strict_types mode of the unit that instruction came from,
	                            * published beside nCurLine. Read by the argument binder when
	                            * an OP_CALL carries no compiled call map — which is every
	                            * ENGINE-dispatched call (magic method, property hook), where
	                            * php still applies the calling file's mode. */
	sxi32 nLastErrType;        /* error_get_last(): severity of the last UNHANDLED diagnostic
	                            * (0 = none yet). php records one even when '@' or
	                            * error_reporting() hides it, but NOT when a user handler
	                            * claimed it by returning true. */
	sxu32 nLastErrLine;        /* ... its line */
	SyBlob sLastErrMsg;        /* ... its message */
	SyBlob sLastErrFile;       /* ... its file */
	/* php 8.5's EG(last_fatal_error_backtrace): the trace a FATAL printed, which
	 * error_get_last() hands back as `trace`. Every diagnostic clears it; a fatal
	 * adopts the array PH7_GenAppendFatalTrace builds, whichever of the two comes
	 * first (the recorder parks a request, the builder parks its array). */
	ph7_value *pFatalTrace;
	ph7_value *pFatalTracePending;
	sxu8 bFatalTraceWanted;
	char zDisplayName[256];    /* Scratch for PH7_VmFuncDisplayName: a closure's INTERNAL name is a
	                            * synthesized unique key ("[closure_3]"), but php shows
	                            * "{closure:file:line}". Valid until the next call. */
	sxu32 nSuperBaseline;      /* SySetUsed(aMemObj) snapshot taken in PH7_VmMakeReady
								* right before the superglobals are created. ph7_vm_reset()
								* releases and truncates aMemObj back to this watermark then
								* rebuilds the per-exec object graph, so a compiled VM can be
								* re-executed (compile-once / execute-many) without state
								* bleed or unbounded heap growth. */
	/* Index of the shared empty-string literal reserved at VM init */
	sxu32 nEmptyStringIdx;
	/* Argument-unpacking capture (PHP 8.1 named-parameter semantics for spreads).
	 * Populated by OP_SPREAD; CALL/NEW derive each call's own arg-count growth from
	 * these runs (VmSpreadOwnExtra) and replay the keys (VmBuildEffectiveArgMap),
	 * then consume this call's runs. See the VmSpreadRun/VmSpreadKey machinery in vm.c. */
	SySet aSpreadRun;          /* VmSpreadRun: one entry per expansion in the current arg list */
	sxu32 nSpreadCallBase;     /* Index into aSpreadRun of the first run owned by the CALL/NEW
	                            * currently dispatching (VmSpreadOwnExtra records it; the replay
	                            * and consume use it instead of an ambiguous pStart scan, which a
	                            * zero-width `...[]` run sharing a nested call's base slot fooled) */
	SySet aSpreadKey;          /* VmSpreadKey: one (off,len) per expanded element, in order */
	SyBlob sSpreadKeyBlob;     /* Backing bytes for the string keys referenced by aSpreadKey */
	SySet aEffArgName;         /* SyString: effective per-actual-slot arg names built at CALL */
	SySet aEffArgRun;          /* sxu32: the written argument each effective slot came from */
	const char *zCmpRefusalClass; /* A native compare handler (ph7_class::xCmp) REFUSED the pair,
	                            * and this is the exception class it named -- php throws
	                            * DateException out of the DateTimeZone handler. Recorded rather
	                            * than raised because PH7_MemObjCmp has no throw boundary: it runs
	                            * under sort(), in_array() and max() as often as under an operator.
	                            * The sites that DO have one (the comparison opcodes, the switch
	                            * arm, the host-call boundary) raise it through
	                            * PH7_CmpRefusalRaise. FIRST refusal wins, like nBoundaryRc: a
	                            * driver that keeps comparing after one must not overwrite the
	                            * message the script will see. 0 when none is pending. */
	char zCmpRefusalMsg[160];  /* ...and its wording, copied out of the hook's context */
	sxi32 iCmpCallbackExc;     /* The dispatch STATUS a comparison callback did not return with
								* (PH7_EXCEPTION, or PH7_ABORT for an UNCAUGHT throw), so the
								* driver (usort/uasort/uksort and the array_udiff/
								* array_uintersect families) can abort and propagate exactly
								* it. Zero when no comparison raised; a comparator has no
								* status channel, so this latch is the only way out. */
	ph7_value *pCastWarned;    /* an integer operator's LEFT float operand whose cast warning
	                            * VmArithOperandCheck already raised (php warns for op1 before
	                            * it looks at op2); VmRejectFloatOperand does not repeat it */
	int bCmpBoolRaised;        /* php's compare_deprecation_thrown: the "Returning bool from
								* comparison function" deprecation was raised by the running
								* sort or diff/intersect merge. Cleared at the ENTRY of every
								* such builtin and never restored, so a comparator that runs
								* another usort() re-arms the outer one, as php's does. */
	int iMbEncoding;           /* mbstring's internal encoding, an MB_ENC_* id from
								* builtin_mb.c; 0 is UTF-8, which is why zeroing the
								* VM leaves php's default in place. */
	sxu8 bMbInternalSet;       /* mb_internal_encoding() named one: default_charset and
								* internal_encoding no longer move it (php's
								* internal_encoding_set) */
	sxu8 bMbHttpOutputSet;     /* ...and the same latch for mb_http_output() */
	int iMbHttpOutput;         /* the HTTP output encoding: a name id, or -2 for "pass" */
	sxu8 bMbOutconv;           /* mb_output_handler() converts this response (php's outconv_enabled) */
	int aMbHttpInput[8];       /* the HTTP input encoding LIST (name ids, -2 "pass"),
								* from input_encoding or default_charset */
	int nMbHttpInput;
	sxu8 bMbHttpIdent;         /* mb_parse_str() identified an input encoding... */
	int iMbHttpIdent;          /* ...this one (a name id, -2 "pass"): mb_http_input() */
	sxu8 aMbDetectOrder[8];    /* mbstring's DETECT ORDER, as builtin_mb.c detect ids. It is
	                            * what `mb_detect_encoding($s)` walks with no list of its
	                            * own, and what `mb_detect_order()` reads and writes. NOT
	                            * what the name `auto` means: that one is the LANGUAGE's
	                            * default order (ASCII, UTF-8) whatever this holds --
	                            * probed, because the two read alike in the default state
	                            * and only diverge once a script has set an order. */
	sxu8 nMbDetectOrder;       /* how many of them; 0 at VM init means the default pair. */
	sxi32 iMbSubstitute;       /* mbstring's substitute code point ('?' at VM init;
								* 0 is a code point a script may really ask for). */
	/* php's MBSTRG(language): the table name mb_language() answers, 0 for
	 * "neutral". It follows mbstring.language, except that a REFUSED value
	 * resets it to neutral while the directive keeps its string. */
	const char *zMbLanguage;
	sxi64 nMbIllegalChars;     /* php's MBSTRG(illegalchars): characters a conversion
	                            * substituted this run (mb_get_info('illegal_chars')) */
	sxu8 iMbSubstMode;         /* how it is written: builtin_mb.c's MB_SUBST_* — the
								* code point itself, nothing at all, or the U+/entity
								* spelling of what could not be represented. php keeps
								* the two apart, so setting "long" does not forget the
								* code point an error character still takes. */
	sxi32 iExitStatus;         /* Script exit status */
	sxu32 nExecEndLine;        /* the line the last VmByteCodeExec stood on when it returned:
	                            * a unit's `return`/exit, for what is freed after it */
	const char *zCliBegin,*zCliRun,*zCliFile,*zCliEnd; /* php CLI's stdin loop (-B/-R/-F/-E):
	                           * PH7_VM_CONFIG_CLI_STDIN_LOOP, run by VmCliStdinLoop */
	sxu8 bCliLoop;             /* ...one of them was given */
	const char *(*xNextScript)(ph7_vm *,void *); /* PH7_VM_CONFIG_NEXT_SCRIPT */
	void *pNextScriptData;
	sxu8 bEvalOwnsUncaught;    /* code php runs through zend_eval_string_ex with its exceptions
	                           * handled (-r code, the stdin loop's codes) is running: an
	                           * exception nothing catches is reported there and then, never
	                           * handed to the set_exception_handler() handler */
	sxu8 bHaltRequested;       /* Set by exit/die (OP_HALT or the builtin) so the halt
								* cascades out of nested execution units (include/require/
								* eval chunks) instead of hard-exiting the process; the
								* top-level executor then runs shutdown callbacks normally. */
	sxu8 bInReset;             /* Set while ph7_vm_reset() bulk-releases the per-exec
								* object pool. Suppresses user __destruct invocation during
								* that teardown: destructors would run arbitrary PHP against a
								* half-reset VM (reference table already gone, $GLOBALS
								* nulled). PH7 never ran
								* global-scope destructors before (release nuked the arena),
								* so this preserves prior semantics while staying crash-safe.
								* Engine-level instance memory is still reclaimed. */
	sxu32 nRecvLine;           /* A parameter's binding is php's RECV, which runs IN the callee:
	                            * a diagnostic its coercion raises names this line (the
	                            * parameter's) and pRecvFile -- while pRecvFrame is still the
	                            * running frame, so user code the coercion calls keeps its own */
	const SyString *pRecvFile;
	void *pRecvFrame;
	sxu8 bNoFrameLoc;          /* Set around a diagnostic raised with NO php frame under it.
								* php then has no file and no line to name and reports the
								* location as `in Unknown on line 0` (its
								* EG(current_execute_data) == NULL branch). See
								* VmDiagnosticWhere. */
	sxu8 bReqStartup;          /* Set while session.auto_start's start runs: php reports it as
	                            * `PHP Request Startup: ...`, not under session_start() */
	sxu8 bFatalNoDisplay;      /* Set while an output handler's throw at the END-OF-REQUEST
								* flush is reported: php's output stack is still marked running
								* then, so a display meant for the OUTPUT is dropped (one sent
								* to stderr is written directly and survives) and the log copy
								* is written as usual (see PH7_VmObFlushAll) */
	sxu8 bFatalBailout;        /* Set by PH7_VmFatalHalt: a fatal error (not an uncaught
								* throwable) ended the script. php's php_error_cb marks every
								* live object destructed before it bails out, so no object
								* that exists now runs __destruct -- not one freed by the
								* unwind, not one the shutdown pass finds. Consumed at the
								* start of shutdown (VmFatalMarkDestructed); an object made
								* after that destructs as usual. */
	sxu8 bShutdownAborted;     /* Set when a destructor in the shutdown pass left an uncaught
								* throwable. php's phase runs under one zend_try, so the first
								* bailout abandons every destructor still owed -- the flag is
								* what carries that decision across the two passes. */
	sxu8 bDtorNoFrame;         /* Set while a destructor the shutdown pass reached is called:
	                            * a NATIVE one (Generator's) runs with no PHP frame under it,
	                            * which its own trace has to say */
	sxu8 bInShutdownDtor;      /* Set while the shutdown destructor pass runs (php's
								* zend_call_destructors, between the shutdown callbacks and
								* the output-buffer flush). php reads this state as
								* `EG(current_execute_data) == NULL`: a non-public __destruct
								* reached with no PHP frame on the stack is not the Error a
								* running program gets but an E_WARNING that says the call was
								* ignored, and the object is left undestructed. */
	ph7_gen_state sCodeGen;    /* Code generator module */
	sxu32 nLastEvalErr;        /* Compile-error count of the most recent VmEvalChunk unit. Unlike
								* sCodeGen.nErr it survives the nested-compile state save/restore,
								* so VmExecDeferredClass can tell whether ITS chunk failed even
								* when the deferred declaration executes inside an outer compile
								* (an autoload-during-compile require). */
	sxu32 nAnonSeq;            /* Anonymous-class sequence number, appended to the synthesized
								* name as `$%x`. php's CG(rtd_key_counter): one counter for the
								* whole request, bumped in COMPILE order, which is what makes
								* two anonymous classes written on the same line distinguishable. */
	int bDeclQuietNext;        /* One-shot: the next nested compile unit is a checked deferred
								* declaration's re-compile (see ph7_gen_state.bDeclQuiet). */
	SyString sDeferAnonName;   /* One-shot synthesized-name override for the next anonymous-class
								* compile: set by VmExecDeferredClass before re-compiling a
								* deferred `new class ... {}` chunk so the runtime-installed
								* class carries the SAME name the site's OP_NEW loads; consumed
								* (cleared) by PH7_CompileAnnonClass. {0,0} otherwise. */
	int nReflectFactory;       /* > 0 while a ReflectionClass door is BUILDING a member reflector
	                            * rather than a user calling its constructor. php's own doors do
	                            * not go through ReflectionMethod::__construct at all -- they are
	                            * handed the function directly -- which is why
	                            * `(new ReflectionClass('Closure'))->getMethod('__invoke')` answers
	                            * and `new ReflectionMethod('Closure','__invoke')` refuses. Here
	                            * both spellings reach the same constructor, so this is what tells
	                            * them apart. Depth-counted; nothing user-visible runs inside the
	                            * window (the constructor it brackets is native). */
	ph7_exec_ctx *pActiveCtx;  /* Currently executing fiber/generator context (NULL in normal code) */
#ifdef PH7_CORO_STACK
	ph7_exec_ctx *pCoroCtx;    /* The fiber whose own native STACK is the one executing, or NULL.
	                            * Unlike pActiveCtx this does not change when the fiber's body
	                            * drives a generator, so it answers the one question the throw
	                            * path asks: is there a fiber to leave? Travels with the
	                            * VM-state swap, so nesting one fiber inside another restores
	                            * the outer one by construction. */
#endif
	ph7_class_instance *pCurFiber; /* The Fiber whose body the running code is inside, or NULL --
	                            * php's EG(active_fiber), which is what Fiber::getCurrent()
	                            * answers. Distinct from pActiveCtx: that one is whatever
	                            * coroutine is executing (a GENERATOR started inside a fiber
	                            * is the active ctx while the fiber is still the current one),
	                            * and it names no object. Saved and restored around a fiber's
	                            * start/resume, so nesting is the call structure itself. */
	ph7_class *pFiberClass;    /* Cached Fiber class pointer for fast dispatch */
	ph7_class *pGeneratorClass; /* Cached Generator class pointer */
	ph7_class *pClosureClass;  /* Cached Closure class pointer (closures are instances of it) */
	ph7_class_instance *pClosureThis; /* Transient: bound $this for a bound PLAIN closure about to be
	                                   * invoked, set by VmClosureUnwrap, consumed (ref transferred) at
	                                   * the OP_CALL user-function frame setup. Owns one reference. */
	ph7_value *apFilterIn[6]; /* php's filter extension's OWN copy of each request array, by
	                       * INPUT_* type (3 unused): taken when the run starts
	                       * (VmFilterInputSnapshot), so filter_input() and friends do not
	                       * see what the script later writes to, or unsets from, $_GET. */
	sxu8 iFilterSapi;     /* which SAPI built the request arrays: 0 embedder, 1 CLI, 2 -S */
	SyBlob sHttpBody;     /* the request body a server request carried: php://input reads it
	                       * (empty under a command line, and for a multipart body php
	                       * itself consumed) */
	SyBlob sHttpCType;    /* that request's Content-Type, as sent */
	sxi64 nHttpCLen;      /* ...its Content-Length (0 without one) */
	sxu8 bHttpCType;      /* ...it sent a Content-Type */
	sxu8 bHttpPost;       /* ...its method is POST */
	sxu8 bHttpBodyTaken;  /* its body was read from the client, as php's SAPI reads it ONCE
	                       * (a POST's at request startup, else the first php://input or
	                       * request_parse_body()): a later read gets an empty body */
	SyBlob sIniStartup;   /* What php's STARTUP says about a `-d`/php.ini value it refuses,
	                       * queued while the table is seeded and reported once, when the
	                       * first run starts (PH7_VmIniStartupReport): entries of a kind
	                       * byte ('W' warning, 'F' fatal) and NUL-terminated text. */
	sxu8 bIniStartupDone;
	SyBlob sBrowscap;     /* the `browscap` file's bytes, read once as the run starts up (php reads
	                       * it in the standard module's startup and never again) */
	sxu8 bBrowscap;       /* ...and whether there was one to read */
	SyBlob *pIniLenient;  /* set: PH7_ParseIniString keeps what it parsed before a syntax error
	                       * and writes the error here instead of raising it (php's browscap
	                       * loader ignores the parse status, so the sections before stay) */
	sxu8 bStartupAbort;     /* a module refused to START (php's "Unable to start ...
	                         * module"): the startup report says so and the script
	                         * never runs, exit status 254 */
	sxu32 nSessHeldIdx;   /* The active session's data once `unset($_SESSION)` took the NAME
	                       * away: php's session module still holds the array and saves it,
	                       * while a new $_SESSION is an unrelated global. A counted pin,
	                       * given back when no session is active. SXU32_HIGH: none. */
	ph7_class_instance *pCallClosure; /* Transient: the Closure object a call is being made THROUGH,
	                       * with a reference of its own. php's call frame holds it until the
	                       * call returns, so its handle is not free for an object the body
	                       * makes; the frame takes it over (VmFrame.pClosureObj), a native
	                       * callee's call drops it at the end, and a stale one is dropped by
	                       * the next call through a Closure. */
	ph7_class *pClosureScope; /* Transient: bound $__scope class for the same bound PLAIN closure
	                           * (private/protected visibility override); consumed alongside pClosureThis. */
	int bClosureUnbound;      /* Transient, same lifetime as pClosureScope: the PLAIN closure about to be
	                           * invoked is a rebind's clone with no `$this`, so the receiver its
	                           * function captured where it was CREATED is not installed. php drops it
	                           * with the unbind (`bindTo(null)`); the capture lives on the shared
	                           * per-instantiation function, which the original closure still runs on.
	                           * PH7_CLOSURE_UNSCOPED says the rebind dropped its class scope as well. */
	ph7_class *pClosureMethodCls; /* Consume-once: the class a METHOD closure's callee is looked up in
	                               * when that is not its receiver's own -- `parent::m(...)`,
	                               * `A::m(...)`, ReflectionMethod::getClosure(). php keeps the resolved
	                               * function, so the call must not find the receiver's override. Armed
	                               * by VmClosureUnwrap, read by the pair dispatch
	                               * (PH7_VmCallUserFunctionWithMap) and the fiber body-finder, cleared
	                               * with bClosureScreened. Owns no reference. */
	ph7_class *pStdClass;      /* Cached stdClass pointer (target of (object) cast + dynamic props) */
	ph7_class *pIncClass;      /* Cached __PHP_Incomplete_Class pointer: unserialize()'s carrier for a
	                            * disallowed or unknown class. Every script-level property access or
	                            * method call on an instance is php's incomplete-object diagnostic
	                            * (PH7_VmIncompleteMsg); the engine itself reads hAttr freely. */
	ph7_class *pArrayAccessClass; /* Cached ArrayAccess interface pointer */
	ph7_class *pCountableClass;   /* Cached Countable interface pointer */
	ph7_class *pStringableClass;  /* Cached Stringable interface pointer */
	ph7_class *pJsonSerializableClass; /* Cached JsonSerializable interface pointer */
	ph7_class *pTraversableClass; /* Cached Traversable interface pointer (iterable type check) */
	/* Pending null-coalesce-assign target on an ArrayAccess subscript.
	 * Set by LOAD_IDX iP2=3 when the key is missing on an ArrayAccess
	 * object; consumed by NULLC_STORE so it can dispatch to offsetSet
	 * instead of writing through the (synthetic) pNos->nIdx. NULLC_STORE
	 * always clears it, matched or not. */
	ph7_class_instance *pCoalesceObj;
	ph7_value sCoalesceKey;
	int bCoalesceArmed;
	sxi64 iTimeLimit;          /* the max_execution_time the running timer was armed
	                            * with, seconds; 0 = none (PH7_VmApplyTimeLimit) */
#ifdef PH7_ENABLE_PCRE
	int iPcreLastError;        /* preg_last_error() return value */
	/* pcre.backtrack_limit / pcre.recursion_limit / pcre.jit, and the match
	 * context they are applied through (pcre2_match_context, made on first use,
	 * freed by PH7_PcreVmRelease). */
	sxi64 iPcreBacktrackLimit;
	sxi64 iPcreRecursionLimit;
	int bPcreJit;
	void *pPcreMatchCtx;
	/* mbstring's regex family (vm_pcre.c). Every field reads as php's default
	 * when it is ZERO, so a freshly zeroed VM already answers "UTF-8" and "pr"
	 * and needs no init hook of its own: iMbReOpt carries MBRE_OPT_SET once a
	 * script has set options, iMbReSyntax holds the syntax letter and 0 means
	 * 'r', and iMbReEnc is an index into builtin_mb.c's encoding table whose
	 * entry 0 is UTF-8. The search state is allocated out of the VM allocator,
	 * so it goes away with the VM. */
	sxu32 iMbReOpt;            /* mb_regex_set_options() bits, 0 = untouched */
	sxu8 iMbReSyntax;          /* its syntax letter, 0 = 'r' */
	int iMbReEnc;              /* mb_regex_encoding(), an encoding-table index */
	sxu8 iMbReRow;             /* ...and its row of the regex name table, 0 = UTF-8 */
	char *zMbReStr;            /* mb_ereg_search_init()'s subject, 0 = none set */
	sxu32 nMbReStr;
	char *zMbRePat;            /* ...and its pattern, 0 = none set */
	sxu32 nMbRePat;
	sxu32 iMbReOptCur;         /* the options that pattern was set with */
	sxu8 iMbReSynCur;
	int iMbReEncCur;           /* ...and the regex encoding it was compiled under */
	sxu32 iMbRePos;            /* the search cursor, a BYTE offset */
	sxu32 *aMbReOv;            /* the last match's offsets, 2 per group */
	int nMbReOv;               /* how many groups are in there; 0 = no match yet */
#endif
#ifdef PH7_ENABLE_LIBXML
	SySet aLibxmlErr;          /* Queued phl_libxml_err entries (libxml_get_errors) */
	SyBlob sLibxmlPend;        /* libxml message text held back because it has no trailing
	                            * newline: php buffers such a fragment and prints it JOINED
	                            * to the next diagnostic, whenever that arrives (see
	                            * PH7_LibxmlCaptureEnd). Reset per request. */
	int bLibxmlInternalErr;    /* libxml_use_internal_errors(true) is active */
	void *pLibxmlLastErr;      /* phl_libxml_err* slot backing libxml_get_last_error */
	void *pXmlDocs;            /* phl_xmldoc registry chain; freed on reset/release */
	void *pXmlLimbo;           /* The OWNERLESS shell (phl_xmldoc with no xmlDoc): every
	                            * constructed-but-never-adopted DOM node -- php's `new
	                            * DOMText('t')`, whose node has NO document until the first
	                            * insertion adopts it -- parks on its orphan set, freed with
	                            * the registry chain it sits on. Lazily created by the DOM's
	                            * constructors; reset to 0 whenever the chain is freed. */
	void *pXmlWriters;         /* XMLWriter registry chain; freed on reset/release */
	void *pXmlParsers;         /* phl_xmlparser registry chain (ext/xml); freed on reset/release */
	void *pPdoConns;           /* phl_pdo registry chain (ext/pdo); freed on reset/release --
	                            * a sqlite3 handle lives outside SyMemBackend, so the
	                            * wholesale release would leak both it and the file lock */
	void *pSq3Conns;           /* phl_sq3 registry chain (ext/sqlite3); freed on reset/release.
	                            * A SEPARATE chain from pPdoConns: the two extensions share
	                            * libsqlite3 and nothing else -- different error model, different
	                            * open flags, different object -- so they own their handles apart */
	void *pCurlHandles;        /* phl_curl registry chain (ext/curl); freed on reset/release --
	                            * a CURL* lives outside SyMemBackend too, and holds a socket
	                            * and a connection cache with it */
	void *pCurlMultis;         /* phl_curlm registry chain (ext/curl); swept BEFORE
	                            * pCurlHandles, since a multi still holds the easy handles
	                            * that were added to it */
	void *pCurlShares;         /* phl_curlsh registry chain (ext/curl); swept AFTER
	                            * pCurlHandles, since a CURLSH an easy handle still names
	                            * refuses to be cleaned up */
	ph7_value sXmlEntLoader;   /* libxml_set_external_entity_loader()'s callable; NULL = default.
	                            * Stored and answered, never invoked: no PHL parse path loads an
	                            * external entity (php's sanitized defaults keep it off too) —
	                            * a recorded divergence. */
	ph7_value sXmlStreamsCtx;  /* libxml_set_streams_context()'s stream-context resource; read by
	                            * nothing until an http:// wrapper exists. */
#endif
	void *pPhars;              /* phl_phar registry chain (ext/phar): every archive this run
	                            * opened, freed on reset/release. php's own cache is
	                            * per-request and behaves the same way. */
	int iPharMung;             /* Phar::mungServer()'s list for this run, as php's bits */
	int iServerJit;            /* code naming $_SERVER has been compiled: bit 1 by the main
	                            * script's compile (kept across a reused VM's runs, since
	                            * php recompiles that script every request), bit 2 during
	                            * this run. php only builds $_SERVER (auto_globals_jit) once
	                            * compiled code names it, and Phar::webPhar() only rewrites
	                            * the array if it exists by then. */
	sxu8 aSuperNamed[3];       /* $_ENV/$_REQUEST/$_SERVER (1/2/3), in the order the code
	                            * compiled before the first run named them; kept across a
	                            * reused VM's runs */
	sxu8 nSuperNamed;
	sxu8 bGlobalsArranged;     /* $GLOBALS has been put in php's order (PH7_VmArrangeGlobals) */
	sxi32 iListFetchCtx;       /* VM_IDX_CTX_LIST_W_CALL resolved: 7 (read) or 1 (write), handed
	                            * by VmExecOpLoadIdx to its core */
	sxu32 nListSrcNonRef;      /* the slot (plus one) naming the destructuring source that is a
	                            * call result and no reference -- PH7_STOREREF_LISTSRC */
	sxu32 aSuperUndef[16];     /* the slots of the superglobals that are UNDEFINED: php has no
	                            * $_SESSION until a session starts or code writes one, and an
	                            * unset() superglobal is gone from its symbol table until a
	                            * write recreates it (PH7_VmSuperUnset) */
	sxu32 nSuperUndef;
	void *pZips;               /* phl_zip registry chain (ext/zip): every archive a ZipArchive
	                            * or a `zip://` open is holding, freed on reset/release */
	void *pLastDir;            /* php's "last opened directory stream": the io_private the
	                            * most recent opendir() handed out, which readdir(),
	                            * rewinddir() and closedir() fall back to when they are
	                            * given null (deprecated since 8.1). Cleared when THAT
	                            * handle is closed and at reset; never owns anything. */
	SyBlob sPharRunning;       /* The archive the running script came from, as Phar::running()
	                            * answers it: set by Phar::mapPhar(), empty outside one. */
#ifdef PH7_ENABLE_NET
	void *pSockets;            /* phl_socket registry chain (ext/sockets); freed on reset/release
	                            * -- a DESCRIPTOR is not the allocator's, so the wholesale
	                            * release would leak the file handle and its port */
	void *pAddrInfos;          /* phl_addrinfo registry chain (ext/sockets), same rule: each
	                            * record holds a copied ai_canonname of its own */
	int iSocketLastErr;        /* php's SOCKETS_G(last_error): the per-REQUEST errno
	                            * socket_last_error() answers with no argument, beside the
	                            * per-socket one every record carries */
#endif
	SyBlob sPharErr;           /* The phar wrapper's open-failure sentence. It has to outlive the
	                            * xOpen that formatted it -- the engine keeps the POINTER and the
	                            * caller prints it after the open returned -- so it cannot be a
	                            * stack buffer (ASan caught exactly that). */
#ifdef PH7_ENABLE_ZLIB
	void *pZlibCtx;            /* phl_zctx registry chain (ext/zlib); freed on reset/release --
	                            * a z_stream's window is libz's own allocation, outside
	                            * SyMemBackend, so the wholesale release would leak it */
	int iZlibLevel;            /* the compression level the NEXT compress.zlib open uses, and
	                            * the strategy with it: gzopen()'s mode string carries both
	                            * ("wb9f") and an xOpen is handed flags rather than the string,
	                            * so the door that parsed them arms them here. Reset to libz's
	                            * defaults by the open that reads them. */
	int iZlibStrategy;
	int bZlibDirect;           /* 1 while a gzopen()-family open is in flight. The two doors
	                            * onto this device report a failure differently: gzopen() reads
	                            * as the FILE open it is ("No such file or directory"), while
	                            * compress.zlib:// is a wrapper and php gives every one of its
	                            * failures the same flat "operation failed". */
#endif
#ifdef PH7_ENABLE_OPENSSL
	void *pSslObjs;            /* phl_ssl_obj registry chain (ext/openssl); freed on reset/release
	                            * -- an X509/EVP_PKEY/X509_REQ is OpenSSL's own allocation, outside
	                            * SyMemBackend, so the wholesale release would leak it */
	void *pSslErrors;          /* phl_ssl_errors: php's 16-slot ring, drained from OpenSSL's own
	                            * error queue after a failure and read one entry at a time by
	                            * openssl_error_string() */
#endif
	/* php numbers every resource with a small sequential id that (int) casts and
	 * "Resource id #N" render, and that distinguishes two live resources from one
	 * another. PHL's resource value is a bare void*, so the id lives in this
	 * per-VM registry: pointer -> phl_res_id, assigned when the resource value
	 * is made (ph7_value_resource) or a stream context is created, which is when
	 * php registers it. Freed with the VM (ids are never recycled). */
	SyHash hResourceId;        /* void* -> phl_res_id* */
	sxu32 nResourceIdNext;     /* Next id to hand out (PH7_RES_ID_FIRST) */
	/* php numbers a stream when it is OPENED, including one a builtin opens,
	 * reads and closes without ever handing it out. The last successful open's
	 * number waits here for the stream value made from that same device and
	 * handle (see PH7_VmResourceOpened). */
	sxu32 nOpenResId;          /* the id that open took, or 0 */
	const ph7_io_stream *pOpenResStream; /* its device */
	void *pOpenResHandle;      /* its handle */
	/* Stream contexts (stream_context_create). The chain owns every context the
	 * script made; pDefaultCtx is the one stream_context_get_default() hands
	 * back and every opener falls back to. */
	void *pStreamCtx;          /* phl_stream_ctx registry chain; freed on reset */
	void *pDefaultCtx;         /* phl_stream_ctx* — the default context, or 0 */
	void *pOpenCtx;            /* the context the open in flight runs under */
	/* The next PH7_StreamOpenHandle() opens the way php's include does
	 * (php_stream_open_for_zend) without being an include: highlight_file(),
	 * php_strip_whitespace() and parse_ini_file() arm it, so allow_url_include
	 * applies while nothing joins get_included_files(). Read and cleared as
	 * the open starts. */
	sxu8 bOpenForInclude;
	/* The next PH7_StreamOpenHandle() is a wrapper's OWN open of what it
	 * wraps (php://filter's resource, compress.zlib://'s file). php hands that
	 * open the outer one's options minus REPORT_ERRORS, so a URL wrapper the
	 * configuration turns off fails it without a word -- the outer open's
	 * "operation failed" is all the script sees. Read and cleared as the open
	 * starts. */
	sxu8 bOpenInner;
	char zOpenMode[16];        /* the mode string the open in flight was ASKED with, when a
	                            * caller had one: php hands a userland wrapper's stream_open()
	                            * the caller's own spelling ('rb', 'w+', 'x'), and PHL could
	                            * only rebuild an approximation from the flag bits -- so
	                            * file_put_contents() told a wrapper it was opening for
	                            * READING. Empty when the opener has no string of its own
	                            * (the C-level readers), and cleared after every open. */
	/* What a FAILED open says. php names the URI the script wrote -- scheme and
	 * all -- and gives the WRAPPER's reason for it, where only the plain-file
	 * wrapper's reason is an errno. PH7_VmGetStreamDevice() advances past the
	 * scheme, so the two halves of the name are remembered here as it does:
	 * zOpenUriTail is the pointer it handed back, and a warning printing THAT
	 * pointer is reporting THIS open and may name the whole thing instead. */
	const char *zOpenUri;      /* the URI as written, or 0 */
	int nOpenUri;              /* its length */
	const char *zOpenUriTail;  /* the scheme-stripped remainder handed to the wrapper */
	const char *zOpenCaller;   /* the FUNCTION reporting this open, for a wrapper that
	                            * raises a diagnostic of its own before the caller's
	                            * (php's resolver failure is two warnings, not one) */
	const char *zOpenErr;      /* the wrapper's own reason for the open in flight, or 0
	                            * for the plain-file wrapper's errno */
	char zOpenErrBuf[512];     /* storage for a reason that has to be BUILT -- a userland
	                            * wrapper names its own class and method, and the http
	                            * wrapper interpolates a host name or a whole status
	                            * line -- since the caller's buffer does not outlive the
	                            * call */
	int nOpenDepth;            /* opens in flight. The three fields above belong to the
	                            * OUTERMOST one: php://filter opens its own resource from
	                            * inside its xOpen, and that inner open would otherwise
	                            * report the RESOURCE's errno under the filter's name --
	                            * and leave zOpenUriTail pointing into a blob it frees on
	                            * the way out. */
	const char *zDirOpenErr;   /* a directory opener's own reason for failing, or 0 for
	                            * errno. Its own slot: an xOpenDir that opens a stream
	                            * runs at depth 1, so zOpenErr would carry THAT open's */
	/* The response headers of the last http:// exchange, one line per '\n'. Two
	 * consumers outlive the handle that produced them: `$http_response_header`,
	 * which the stream layer writes into the frame that called the opener, and
	 * php 8.4's http_get_last_response_headers(), which answers them until
	 * http_clear_last_response_headers() drops the store. */
	SyBlob sHttpRespHdrs;      /* the lines, '\n'-separated */
	sxu8 bHttpRespHdrs;        /* something has been recorded (the getter's NULL/array split) */
	sxu8 bHttpRespFresh;       /* recorded by the open in flight and not yet published */
	sxu8 bHttpGetHeaders;      /* the open in flight is get_headers()', which php makes
	                            * two things at once: a context with `ignore_errors` on,
	                            * so a refused status is an ordinary set of headers, and
	                            * STREAM_ONLY_GET_HEADERS, which skips the dechunk filter
	                            * and so KEEPS the Transfer-Encoding header the ordinary
	                            * read consumes */
	/* Stream filters (stream_filter_append and the php://filter wrapper). The
	 * chain owns every filter INSTANCE the script created, so one that is never
	 * removed still goes back at reset. */
	void *pStreamFilter;       /* phl_stream_filter registry chain; freed on reset */
	void *pUserFilters;        /* stream_filter_register() name => class chain */
	void *pFilterCall;         /* phl_brigade_res* — the `$out` of the filter() call
	                            * in flight, which is what stream_bucket_new()
	                            * hangs its token on */
	SyString *pCalleeName;     /* the builtin currently running, for diagnostics
	                            * raised where no ph7_context reaches (see vm_exec.c) */
	ph7_vm *pNext,*pPrev;      /* List of active VM's */
	sxu32 nMagic;              /* Sanity check against misuse */
};
/*
 * Allowed value for ph7_vm.nMagic
 */
#define PH7_VM_INIT   0xFADE9512  /* VM correctly initialized */
#define PH7_VM_RUN    0xEA271285  /* VM ready to execute PH7 bytecode */
#define PH7_VM_EXEC   0xCAFE2DAD  /* VM executing PH7 bytecode */
#define PH7_VM_STALE  0xBAD1DEAD  /* Stale VM */
/*
 * Error codes according to the PHP language reference manual.
 */
enum iErrCode
{
	E_ERROR             = 1,   /* Fatal run-time errors. These indicate errors that can not be recovered
							    * from, such as a memory allocation problem. Execution of the script is
							    * halted.
								* The only fatal error under PH7 is an out-of-memory. All others erros
								* even a call to undefined function will not halt script execution.
							    */
	E_WARNING           = 2,   /* Run-time warnings (non-fatal errors). Execution of the script is not halted.  */
	E_PARSE             = 4,   /* Compile-time parse errors. Parse errors should only be generated by the parser.*/
	E_NOTICE            = 8,   /* Run-time notices. Indicate that the script encountered something that could
							    * indicate an error, but could also happen in the normal course of running a script.
							    */
	E_CORE_WARNING      = 16,  /* Fatal errors that occur during PHP's initial startup. This is like an E_ERROR
							    * except it is generated by the core of PHP.
							    */
	E_USER_ERROR        = 256,  /* User-generated error message.*/
	E_USER_WARNING      = 512,  /* User-generated warning message.*/
	E_USER_NOTICE       = 1024, /* User-generated notice message.*/
	E_STRICT            = 2048, /* Enable to have PHP suggest changes to your code which will ensure the best interoperability
								 * and forward compatibility of your code.
								 */
	E_RECOVERABLE_ERROR = 4096, /* Catchable fatal error. It indicates that a probably dangerous error occured, but did not
								 * leave the Engine in an unstable state. If the error is not caught by a user defined handle
								 * the application aborts as it was an E_ERROR.
								 */
	E_DEPRECATED        = 8192, /* Run-time notices. Enable this to receive warnings about code that will not
								 * work in future versions.
								 */
	E_USER_DEPRECATED   = 16384, /* User-generated warning message. */
	E_ALL               = 32767  /* All errors and warnings */
};
/*
 * Each VM instruction resulting from compiling a PHP script is represented
 * by one of the following OP codes.
 * The program consists of a linear sequence of operations. Each operation
 * has an opcode and 3 operands.Operands P1 is an integer.
 * Operand P2 is an unsigned integer and operand P3 is a memory address.
 * Few opcodes use all 3 operands.
 */
enum ph7_vm_op {
  PH7_OP_DONE =   1,   /* Done */
  PH7_OP_HALT,         /* Halt */
  PH7_OP_LOAD,         /* Load memory object */
  PH7_OP_LOADC,        /* Load constant */
  PH7_OP_LOAD_IDX,     /* Load array entry */
  PH7_OP_LOAD_MAP,     /* Load hashmap('array') */
  PH7_OP_LOAD_LIST,    /* Load list */
  PH7_OP_LOAD_CLOSURE, /* Load closure */
  PH7_OP_LOAD_FCC,     /* Load first-class callable: wrap a function/method as a Closure */
  PH7_OP_NOOP,         /* NOOP */
  PH7_OP_JMP,          /* Unconditional jump */
  PH7_OP_JZ,           /* Jump on zero (FALSE jump) */
  PH7_OP_JNZ,          /* Jump on non-zero (TRUE jump) */
  PH7_OP_POP,          /* Stack POP */
  PH7_OP_CAT,          /* Concatenation */
  PH7_OP_CVT_INT,      /* Integer cast */
  PH7_OP_CVT_STR,      /* String cast */
  PH7_OP_CVT_REAL,     /* Float cast */
  PH7_OP_CALL,         /* Function call */
  PH7_OP_UMINUS,       /* Unary minus '-'*/
  PH7_OP_UPLUS,        /* Unary plus '+'*/
  PH7_OP_BITNOT,       /* Bitwise not '~' */
  PH7_OP_LNOT,         /* Logical not '!' */
  PH7_OP_MUL,          /* Multiplication '*' */
  PH7_OP_DIV,          /* Division '/' */
  PH7_OP_MOD,          /* Modulus '%' */
  PH7_OP_POW,          /* Exponentiation '**' */
  PH7_OP_ADD,          /* Add '+' */
  PH7_OP_SUB,          /* Sub '-' */
  PH7_OP_SHL,          /* Left shift '<<' */
  PH7_OP_SHR,          /* Right shift '>>' */
  PH7_OP_LT,           /* Less than '<' */
  PH7_OP_LE,           /* Less or equal '<=' */
  PH7_OP_GT,           /* Greater than '>' */
  PH7_OP_GE,           /* Greater or equal '>=' */
  PH7_OP_SPACESHIP,    /* Spaceship '<=>' */
  PH7_OP_EQ,           /* Equal '==' */
  PH7_OP_NEQ,          /* Not equal '!=' */
  PH7_OP_TEQ,          /* Type equal '===' */
  PH7_OP_TNE,          /* Type not equal '!==' */
  PH7_OP_BAND,         /* Bitwise and '&' */
  PH7_OP_BXOR,         /* Bitwise xor '^' */
  PH7_OP_BOR,          /* Bitwise or '|' */
  PH7_OP_LAND,         /* Logical and '&&','and' */
  PH7_OP_LOR,          /* Logical or  '||','or' */
  PH7_OP_LXOR,         /* Logical xor 'xor' */
  PH7_OP_STORE,        /* Store Object */
  PH7_OP_STORE_IDX,    /* Store indexed object */
  PH7_OP_STORE_IDX_REF,/* Store indexed object by reference */
  PH7_OP_PULL,         /* Stack pull */
  PH7_OP_SWAP,         /* Stack swap */
  PH7_OP_YIELD,        /* Stack yield */
  PH7_OP_YIELD_FROM,   /* Generator delegation (yield from <iterable>) */
  PH7_OP_CVT_BOOL,     /* Boolean cast */
  PH7_OP_CVT_NUMC,     /* Numeric (integer,real or both) type cast */
  PH7_OP_INCR,         /* Increment ++ */
  PH7_OP_DECR,         /* Decrement -- */
  PH7_OP_NEW,          /* new */
  PH7_OP_CLONE,        /* clone */
  PH7_OP_ADD_STORE,    /* Add and store '+=' */
  PH7_OP_SUB_STORE,    /* Sub and store '-=' */
  PH7_OP_MUL_STORE,    /* Mul and store '*=' */
  PH7_OP_DIV_STORE,    /* Div and store '/=' */
  PH7_OP_MOD_STORE,    /* Mod and store '%=' */
  PH7_OP_POW_STORE,    /* Pow and store '**=' */
  PH7_OP_CAT_STORE,    /* Cat and store '.=' */
  PH7_OP_SHL_STORE,    /* Shift left and store '>>=' */
  PH7_OP_SHR_STORE,    /* Shift right and store '<<=' */
  PH7_OP_BAND_STORE,   /* Bitand and store '&=' */
  PH7_OP_BOR_STORE,    /* Bitor and store '|=' */
  PH7_OP_BXOR_STORE,   /* Bitxor and store '^=' */
  PH7_OP_CONSUME,      /* Consume VM output */
  PH7_OP_LOAD_REF,     /* Load reference */
  PH7_OP_STORE_REF,    /* Store a reference to a variable*/
  PH7_OP_MEMBER,       /* Class member run-time access */
  PH7_OP_UPLINK,       /* Run-Time frame link */
  PH7_OP_CVT_NULL,     /* NULL cast */
  PH7_OP_CVT_ARRAY,    /* Array cast */
  PH7_OP_CVT_OBJ,      /* Object cast */
  PH7_OP_FOREACH_INIT, /* For each init */
  PH7_OP_FOREACH_STEP, /* For each step */
  PH7_OP_IS_A,         /* Instanceof */
  PH7_OP_LOAD_EXCEPTION,/* Load an exception */
  PH7_OP_POP_EXCEPTION, /* POP an exception */
  PH7_OP_THROW,         /* Throw exception */
  PH7_OP_SWITCH,        /* Switch operation */
  PH7_OP_MATCH,         /* Match expression (PHP 8.0) */
  PH7_OP_ERR_CTRL,     /* Error control */
  PH7_OP_DUP,          /* Duplicate top of stack */
  PH7_OP_NULLC,         /* Null coalescing ?? */
  PH7_OP_NULLC_JMP,     /* Null coalescing assign short-circuit jump */
  PH7_OP_NULLC_STORE,   /* Null coalescing assign store */
  PH7_OP_NULLSAFE_JMP,  /* Nullsafe (?->) short-circuit jump */
  PH7_OP_SPREAD,        /* Mark TOS for argument unpacking (...$arr) */
  PH7_OP_FLAG_SPREAD,   /* Flag TOS as a spread source for the next LOAD_MAP */
  PH7_OP_CATCH,         /* Bind the in-flight exception into a catch variable (ROOT C inline catch) */
  PH7_OP_END_FINALLY,   /* Terminate an inline finally: dispatch the pending action (ROOT C) */
  PH7_OP_SET_FINALLY_RET,/* Seed a pending RETURN and enter the innermost enclosing finally (ROOT C) */
  PH7_OP_SET_FINALLY_JMP,/* Seed a pending BREAK/CONTINUE (jump target) and enter a finally (ROOT C) */
  PH7_OP_CATCH_JMP,     /* Jump to iP2, leaving the try/catch structures iP1 describes (see
                         * PH7_CATCH_JMP_P1): LEVELS detached catch/finally mini-programs and
                         * CROSS enclosing trys whose OP_POP_EXCEPTION the jump skips. Two
                         * regimes. LEVELS > 0: iP2 is a pc in the OWNING body's bytecode, which
                         * this mini-program cannot address — park it on that body's frame and
                         * end the mini-program; each try's OP_POP_EXCEPTION landing pad on the
                         * way out decrements, and the last one drains CROSS and takes the jump,
                         * exactly as it materializes a catch's parked `return`. LEVELS == 0:
                         * iP2 is in THIS array (a `goto` out of a try body) — just drain CROSS
                         * and jump. Emitted for break/continue/goto alike. */
  PH7_OP_UNSET_VAR,     /* unset($name): drop ONE name binding (p3 = name), never the shared slot */
  PH7_OP_CALL_INIT,     /* Screen a call's callee where it is WRITTEN, before its arguments run:
                         * php resolves one at INIT_FCALL / INIT_DYNAMIC_CALL and raises the
                         * direct dispatch's own Error there. Emitted only for a callee the
                         * following OP_CALL would be the first to look at — a member callee
                         * was already screened by its OP_MEMBER. iP2 = 1 when the compiler
                         * namespace-qualified the name, which the global fallback needs. */
  PH7_OP_ROT_CALLEE,    /* Rotate this call's CALLEE — which the codegen pushed BEFORE the
                         * arguments, because php resolves a callee where it is written — up
                         * to the top of the stack, so OP_CALL sees the [args…][callee] layout
                         * its whole dispatch is written against. iP1 = compile-time argument
                         * count, iP2 = PH7_ROT_* flags (SPREAD: re-derive the runtime count
                         * from this call's unpack runs; TWOSLOT: the callee is an OP_MEMBER
                         * method pair [receiver][name], not a single value). */
  PH7_OP_NAMED_SEND,    /* Screen a NAMED argument where it is sent: php resolves the name at
                         * the SEND of that argument, so an unknown name (or one a positional
                         * argument already filled) throws before a later argument runs and
                         * before a plain `$var` operand is read. Emitted after the argument's
                         * own expression; the callee is still BELOW the argument region.
                         * iP1 = the argument's compile-time position, iP2 = PH7_ROT_SPREAD when
                         * an unpack precedes it (| PH7_ROT_NEW for a `new`'s list), p3 = the
                         * call's VmCallArgMap. */
  PH7_OP_FUNC_DECL,     /* Bind a CONDITIONAL function declaration: p3 = ph7_vm_func. php binds
                         * a function written at a unit's top level when the unit compiles and
                         * one written anywhere else (inside an `if`, a loop, another function's
                         * body) when execution REACHES it -- which is what makes
                         * `if (!function_exists('f')) { function f(){} }` a no-op when `f`
                         * exists, and every symfony/polyfill-* package harmless beside a real
                         * mbstring. Redeclaring is php's runtime fatal, raised here. */
  PH7_OP_CLASS_DEFER,   /* Deferred class declaration: p3 = VmDeferredClass. Compile-time
                         * resolution of a parent/interface/trait failed (autoloader not yet
                         * REGISTERED — the declaring file's own statements had not run), so the
                         * whole declaration re-compiles here, at its execution point, where
                         * spl_autoload_register has taken effect. php's own model: classes with
                         * unresolved parents are declared in execution order, not hoisted. */
  PH7_OP_CLASS_OBLIGE,  /* Settle a class's unresolved variance pairs where its declaration
                         * RUNS: p3 = VmClassObligeSet. Autoloads what they name, then checks
                         * them again; one still open is php's compile fatal. */
  PH7_OP_CLASS_DECLARE, /* Declare a class php does not early-bind where its statement RUNS:
                         * p3 = the PH7_CLASS_HIDDEN class, put into hClass here. */
  PH7_OP_SNAPSHOT       /* Give the top P1 stack slots their own copy of the string bytes they
                         * were loaded from (P1 = 0 means the top slot alone). A value copy only
                         * BORROWS the source's bytes (PH7_MemObjLoad), which is right while the
                         * source cannot change and wrong the moment it can: a value already
                         * pushed then reads a LATER write to that source through the alias, with
                         * the length it captured at the push. Emitted where something that can
                         * RUN still sits between a push and the instruction that consumes it --
                         * a by-value argument before a later argument, an array literal's
                         * entries before a later entry, a binary operator's left operand before
                         * its right -- and nowhere else, so ordinary code pays nothing for it. */
  ,PH7_OP_PICK          /* Push a copy of the stack slot P1 below the top (P1 = 0 is DUP).
                         * php evaluates an assignment target's dynamic subscript and property
                         * NAMES before the assigned value and performs the FETCHES after it, so
                         * `$a[k()] = v()` runs k() first and only then vivifies. A stack machine
                         * cannot emit that in one pass: the names are pushed first, the value
                         * lands on top of them, and the access chain -- emitted last, so nothing
                         * it creates is visible to the value -- reads each name back from where
                         * it was parked. That read is this. */
  ,PH7_OP_CONST_DECL    /* Declare a global `const` here, where its statement RUNS: p3 =
                         * VmConstDecl, the value on top of the stack (popped). php binds
                         * one at ZEND_DECLARE_CONST, so a name read before the statement
                         * is undefined and a second declaration of a taken name warns
                         * and keeps the first value, exactly as define() does. */
  ,PH7_OP_FOREACH_FREE  /* End the foreach walk p3 (ph7_foreach_info) where its statement
                         * ends -- every way out lands here: the subject was empty, the
                         * walk ran dry, or a `break` left it. php frees the iterator
                         * there (FE_FREE), so a generator left mid-loop runs its pending
                         * `finally` and an object the subject held dies at the loop's
                         * end, not when the activation does. A no-op once the walk ran
                         * dry, which already ended it. */
  ,PH7_OP_TICKS         /* php's ZEND_TICKS: one tick of `declare(ticks=P1)`. Emitted after
                         * every statement compiled under that directive (php's own skip
                         * rules: not after a block, a label or an empty statement, and not
                         * when the statement's last instruction already is a tick). Every
                         * P1th tick runs the register_tick_function() callbacks. */
  ,PH7_OP_STATIC        /* Bind the running function's static variable P2 where its `static`
                         * statement RUNS, evaluating its initializer the first time. php
                         * binds one there (BIND_STATIC): before the statement the name is
                         * an ordinary undefined local, a static in a branch not taken is
                         * never bound, and an initializer that throws leaves the static
                         * uninitialized for the next call to try again. */
};
/*
 * PH7_OP_CATCH_JMP.iP1 payload. Both halves are nesting depths of the source, never
 * large: LEVELS = detached catch/finally boundaries the jump leaves (0 = none, it
 * stays in this bytecode array), CROSS = enclosing try activations whose
 * OP_POP_EXCEPTION the jump skips, and whose finally it must therefore drain itself.
 */
#define PH7_CATCH_JMP_P1(LEVELS,CROSS) \
	((sxi32)((((sxu32)(CROSS)) << 16) | ((sxu32)(LEVELS) & 0xFFFFu)))
#define PH7_CATCH_JMP_LEVELS(P1) ((sxu16)((sxu32)(P1) & 0xFFFFu))
#define PH7_CATCH_JMP_CROSS(P1)  ((sxu16)(((sxu32)(P1) >> 16) & 0xFFFFu))
/* LOAD_MAP.iP2 bit flags */
#define PH7_NOOP_ARRAYKEY 0x4B4559 /* OP_NOOP's P1: check the explicit key of the array-literal pair
                               * just pushed (TOS-1), at its line -- php inserts pair by pair. A value
                               * no other operand carries: an instruction rewritten into a NOOP keeps
                               * whatever P1 it had unless the rewrite clears it */
#define PH7_LOADMAP_CONSTEXPR 0x01 /* The literal is part of a CONSTANT EXPRESSION: php evaluates it
                                    * by its own walker, which spreads an array and nothing else
                                    * (see PH7_GenMarkConstExpr) */
/* LOADC.iP1 bit flags */
#define PH7_LOADC_EXPAND   0x01 /* Candidate for constant/function/class expansion */
#define PH7_LOADC_NOKEY    0x04 /* The nil this pushes is an ABSENT array-literal key (auto-index),
                                 * not an explicit `null =>` one. The two are both MEMOBJ_NULL on the
                                 * stack, and LOAD_MAP must tell them apart: an absent key auto-indexes
                                 * silently, an explicit null key deprecates and stores under "". */
#define PH7_LOADC_ABSOLUTE 0x02 /* Fully-qualified — skip namespace prefixing */
#define PH7_LOADC_NOGLOBAL 0x08 /* The p3 candidate came from a `use const` import, which php
                                 * resolves WITHOUT a global fallback: if that exact name is
                                 * undefined the read is an Error, even when a global constant
                                 * of the imported alias's short name exists. */
#define PH7_LOADC_CLASSMAGIC 0x10 /* A trait's `__CLASS__`, which php leaves to the run time: the class
                                   * using the trait (PH7_VmClassMagicValue). It is no constant, so no
                                   * table lookup answers it -- a script may define() a `__CLASS__` of its
                                   * own, which constant() reads and this does not. Carried with
                                   * PH7_LOADC_EXPAND, so every compile-time folder leaves it alone. */
/* ROT_CALLEE.iP2 — what the rotation has to know about the region it is turning over. */
#define PH7_ROT_SPREAD  0x1 /* This call unpacks: the runtime argument count is iP1 plus the net
                             * growth of its OWN captured spread runs (VmSpreadOwnExtra). */
#define PH7_ROT_TWOSLOT 0x2 /* The callee is an OP_MEMBER method pair — [receiver][method name] —
                             * which OP_CALL reads as two slots ($this / the late-static-binding
                             * class from the receiver, the name from the top). A __call routing
                             * collapses that pair to ONE marked carrier slot at run time, which
                             * the handler detects rather than guessing. */
#define PH7_ROT_NEW     0x4 /* NAMED_SEND.iP2 only: the slot below the arguments is a `new`'s
                             * CLASS operand (left by its screen pass), so the name is asked
                             * of that class's constructor, not looked up as a function. */
#define PH7_ROT_ANON    0x8 /* NAMED_SEND.iP2 only, with PH7_ROT_NEW: an anonymous class's list.
                             * Nothing stands below its arguments; the class is the one the
                             * map's sNewAnon names. */
#define PH7_ROT_READ    0x10 /* NAMED_SEND.iP2 only: a later argument can run code, so the deferred
                             * operand just pushed is read (warned for, or created for a
                             * by-reference formal) here, at its own SEND, as php reads it. */
#define PH7_ROT_POSITIONAL 0x20 /* NAMED_SEND.iP2 only, with PH7_ROT_READ: the argument has no
                             * name -- the instruction is that read alone. */
#define PH7_ROT_FRAMELESS 0x40 /* NAMED_SEND.iP2 only, with PH7_ROT_POSITIONAL: a plain `$var` in a
                             * call php compiles frameless, which a builtin callee reads at the
                             * call; only a function of the namespace's own reads it here. */
/* CALL.iP2 — a bit SET, not the plain hasSpread boolean it started as. */
#define PH7_CALL_SPREAD    0x1 /* This call unpacks (the ROT_SPREAD of the call itself). */
#define PH7_CALL_CONSTRUCT 0x2 /* This call was emitted by a language CONSTRUCT's codegen --
                                * `isset`, `empty`, `unset`, `eval`, `print`, `include`,
                                * `include_once`, `require`, `require_once`. Each is dispatched
                                * here as a host function of the same name, and php has no such
                                * function: `function_exists('empty')` is false there and every
                                * other name door agrees. The implementations stay registered and
                                * stay hidden (ph7_user_func::bConstruct), and this bit is what
                                * says the ENGINE spelled the name -- the exact counterpart of
                                * MEMOBJ_AUX_ENGINEFN for the compiled-function table. A script
                                * cannot produce a call site carrying it: every one of those
                                * names is a lexer KEYWORD, so the only OP_CALL that can ever
                                * name one comes from the construct codegen. */
#define PH7_CALL_DYNAMIC   0x4 /* The callee is an expression php's compiler does not fold into
                                * a name -- a cast, a ternary, `??`, a call, a constant in
                                * parentheses -- so php makes the call dynamic
                                * (ZEND_INIT_DYNAMIC_CALL) even when its value is a string. */
/* CALL_INIT.iP2 — the same two compile-time questions, asked one instruction earlier.
 * (Its own bit names: the value is not a CALL's iP2 and the two never mix.) */
#define PH7_CALLINIT_NAMESPACED 0x1 /* The callee name was written unqualified inside a namespace,
                                     * so php's global fallback may still resolve it. */
#define PH7_CALLINIT_CONSTRUCT  0x2 /* PH7_CALL_CONSTRUCT's twin: the call this screens is a
                                     * language construct's, whose callee is a host function no
                                     * script can name. The screen asks PH7_VmIsCallable, which
                                     * (rightly) answers NO for those nine names, so it has to
                                     * stand down here exactly as the OP_CALL lookup does. */
/* MEMBER.iP2 — member-access context. 0=read is the default; the unset/isset/empty modes mirror the
 * array LOAD_IDX context modes so unset()/isset()/empty() on a property behave like on an array elem. */
/* Two of PH7_OP_LOAD_IDX's own iP2 context codes (they do NOT line up with the
 * PH7_MEMBER_* set below). Shared because the PROPERTY opcode has to recognize the
 * base of an unset-subscript: `unset($o->p[$k])` reaches into what $p holds, which
 * is an indirect modification of $p. */
#define VM_IDX_CTX_UNSET 5
/* An INTERMEDIATE subscript of an unset chain (`unset($a['k']['n'])`): every unset
 * rule applies to it — COW-separate the parent, never vivify a missing key, unset's
 * own wording for a bad base — except the removal itself, which belongs to the
 * OUTERMOST subscript alone. */
#define VM_IDX_CTX_UNSET_BASE 10
/* A READ-MODIFY-WRITE subscript (`$a[k] += v`, `$a[k]++`, `$a[k] .= v`) — php's
 * BP_VAR_RW fetch. It needs a writable slot exactly as the plain write context
 * (1) does, and everything downstream treats it as one; the single thing that
 * separates them is that php READS the element first, so a missing key WARNS
 * before it is created. Every level of a chain carries it (`$a['x']['y'] += 1`
 * warns for both), which is why it is a compile-time context and not a peek at
 * the instruction that follows. */
#define VM_IDX_CTX_RMW 11
/* A by-reference destructuring fetch under a source written as a CALL
 * (`[&$f] = f();`) -- php's ZEND_FETCH_LIST_W. Out of a container that is no
 * reference (the call result named by PH7_STOREREF_LISTSRC, or a value read out
 * of one) it is E_NOTICE "Attempting to set reference to non referenceable
 * value" and the plain destructuring read (7); otherwise the write fetch (1). */
#define VM_IDX_CTX_LIST_W_CALL 12
#define VM_IDX_IS_UNSET(iP2) ((iP2) == VM_IDX_CTX_UNSET || (iP2) == VM_IDX_CTX_UNSET_BASE)
#define PH7_MEMBER_READ   0 /* attribute read */
#define PH7_MEMBER_METHOD 1 /* method-call preparation */
#define PH7_MEMBER_UNSET  2 /* unset($o->p): remove the property */
#define PH7_MEMBER_ISSET  3 /* isset($o->p): silent on a read-miss */
#define PH7_MEMBER_EMPTY  4 /* empty($o->p): silent on a read-miss */
#define PH7_MEMBER_WRITE  5 /* write-lvalue base ($o->arr[..]=, $o->p??=): auto-create a missing prop */
#define PH7_MEMBER_REF_TARGET 6 /* reference-store target ($o->p =& $x, C::$s =& $x): resolve the
                                 * property slot and stash it for the following OP_STORE_REF; skip
                                 * the read/hook/magic machinery (a ref bind neither reads nor coerces) */
#define PH7_MEMBER_DEFPATH 7    /* D1 commit 2: deferred by-ref/by-value property call arg ($o->p). Reads a
                                 * present property (like READ); on a miss/magic, records the lvalue path
                                 * (MEMOBJ_AUX_DEFPATH) that OP_CALL re-walks in vivify or read+warn mode */
#define PH7_MEMBER_COALESCE 9 /* `$o->p ?? d`: php's THIRD accessor level, between a read and an
                               * isset(). Silent on a read-miss like isset()/empty(), but the
                               * expression takes the property's VALUE, not a truth: __isset()
                               * GATES the access and __get() (or a get HOOK) ANSWERS it, and
                               * with no __isset declared the accessor answers on its own.
                               * `??` used to compile as PH7_MEMBER_ISSET, so every accessor
                               * path handed the coalesce a BOOLEAN. */
#define PH7_MEMBER_LIST_TARGET 8 /* positional list-destructuring store target ([$o->p] = [...]): a pure
                                  * write whose value arrives only at the following OP_LOAD_LIST, which
                                  * writes the slot directly (with typed-slot enforcement). Skip the
                                  * uninitialized-typed read Error and the __get consult, and vivify a
                                  * missing property like a write base */
/* -- END-OF INSTRUCTIONS -- */
/*
 * Expression Operators ID.
 */
enum ph7_expr_id {
	EXPR_OP_NEW = 1,   /* new */
	EXPR_OP_CLONE,     /* clone */
	EXPR_OP_ARROW,     /* -> */
	EXPR_OP_NULLSAFE_ARROW, /* ?-> (PHP 8.0 nullsafe) */
	EXPR_OP_DC,        /* :: */
	EXPR_OP_SUBSCRIPT, /* []: Subscripting */
	EXPR_OP_FUNC_CALL, /* func_call() */
	EXPR_OP_INCR,      /* ++ */
	EXPR_OP_DECR,      /* -- */
	EXPR_OP_BITNOT,    /* ~ */
	EXPR_OP_UMINUS,    /* Unary minus  */
	EXPR_OP_UPLUS,     /* Unary plus */
	EXPR_OP_TYPECAST,  /* Type cast [i.e: (int),(float),(string)...] */
	EXPR_OP_ALT,       /* @ */
	EXPR_OP_INSTOF,    /* instanceof */
	EXPR_OP_LOGNOT,    /* logical not ! */
	EXPR_OP_MUL,       /* Multiplication */
	EXPR_OP_DIV,       /* division */
	EXPR_OP_MOD,       /* Modulus */
	EXPR_OP_POW,       /* Exponentiation ** */
	EXPR_OP_ADD,       /* Addition */
	EXPR_OP_SUB,       /* Substraction */
	EXPR_OP_DOT,       /* Concatenation */
	EXPR_OP_SHL,       /* Left shift */
	EXPR_OP_SHR,       /* Right shift */
	EXPR_OP_LT,        /* Less than */
	EXPR_OP_LE,        /* Less equal */
	EXPR_OP_GT,        /* Greater than */
	EXPR_OP_GE,        /* Greater equal */
	EXPR_OP_SPACESHIP, /* Spaceship <=> */
	EXPR_OP_EQ,        /* Equal == */
	EXPR_OP_NE,        /* Not equal != <> */
	EXPR_OP_TEQ,       /* Type equal === */
	EXPR_OP_TNE,       /* Type not equal !== */
	EXPR_OP_BAND,      /* Biwise and '&' */
	EXPR_OP_REF,       /* Reference operator '&' */
	EXPR_OP_XOR,       /* bitwise xor '^' */
	EXPR_OP_BOR,       /* bitwise or '|' */
	EXPR_OP_LAND,      /* Logical and '&&','and' */
	EXPR_OP_LOR,       /* Logical or  '||','or'*/
	EXPR_OP_LXOR,      /* Logical xor 'xor' */
	EXPR_OP_QUESTY,    /* Ternary operator '?' */
	EXPR_OP_NULLC,     /* Null coalescing '??' */
	EXPR_OP_ASSIGN,    /* Assignment '=' */
	EXPR_OP_ADD_ASSIGN, /* Combined operator: += */
	EXPR_OP_SUB_ASSIGN, /* Combined operator: -= */
	EXPR_OP_MUL_ASSIGN, /* Combined operator: *= */
	EXPR_OP_DIV_ASSIGN, /* Combined operator: /= */
	EXPR_OP_MOD_ASSIGN, /* Combined operator: %= */
	EXPR_OP_POW_ASSIGN, /* Combined operator: **= */
	EXPR_OP_DOT_ASSIGN, /* Combined operator: .= */
	EXPR_OP_AND_ASSIGN, /* Combined operator: &= */
	EXPR_OP_OR_ASSIGN,  /* Combined operator: |= */
	EXPR_OP_XOR_ASSIGN, /* Combined operator: ^= */
	EXPR_OP_SHL_ASSIGN, /* Combined operator: <<= */
	EXPR_OP_SHR_ASSIGN, /* Combined operator: >>= */
	EXPR_OP_NULLC_ASSIGN, /* Combined operator: null coalescing assign */
	EXPR_OP_PIPE,       /* PHP 8.5 pipe operator: |> */
	EXPR_OP_COMMA       /* Comma expression */
};
/*
 * Very high level tokens.
 */
#define PH7_TOKEN_RAW 0x001 /* Raw text [i.e: HTML,XML...] */
#define PH7_TOKEN_PHP 0x002 /* PHP chunk */
/*
 * Lexer token codes
 * The following set of constants are the tokens recognized
 * by the lexer when processing PHP input.
 * Important: Token values MUST BE A POWER OF TWO.
 */
#define PH7_TK_INTEGER   0x0000001  /* Integer */
#define PH7_TK_REAL      0x0000002  /* Real number */
#define PH7_TK_NUM       (PH7_TK_INTEGER|PH7_TK_REAL) /* Numeric token,either integer or real */
#define PH7_TK_KEYWORD   0x0000004 /* Keyword [i.e: while,for,if,foreach...] */
#define PH7_TK_ID        0x0000008 /* Alphanumeric or UTF-8 stream */
#define PH7_TK_DOLLAR    0x0000010 /* '$' Dollar sign */
#define PH7_TK_OP        0x0000020 /* Operator [i.e: +,*,/...] */
#define PH7_TK_OCB       0x0000040 /* Open curly brace'{' */
#define PH7_TK_CCB       0x0000080 /* Closing curly brace'}' */
#define PH7_TK_NSSEP     0x0000100 /* Namespace separator '\' */
#define PH7_TK_LPAREN    0x0000200 /* Left parenthesis '(' */
#define PH7_TK_RPAREN    0x0000400 /* Right parenthesis ')' */
#define PH7_TK_OSB       0x0000800 /* Open square bracket '[' */
#define PH7_TK_CSB       0x0001000 /* Closing square bracket ']' */
#define PH7_TK_DSTR      0x0002000 /* Double quoted string "$str" */
#define PH7_TK_SSTR      0x0004000 /* Single quoted string 'str' */
#define PH7_TK_HEREDOC   0x0008000 /* Heredoc <<< */
#define PH7_TK_NOWDOC    0x0010000 /* Nowdoc <<< */
#define PH7_TK_COMMA     0x0020000 /* Comma ',' */
#define PH7_TK_SEMI      0x0040000 /* Semi-colon ";" */
#define PH7_TK_BSTR      0x0080000 /* Backtick quoted string [i.e: Shell command `date`] */
#define PH7_TK_COLON     0x0100000 /* single Colon ':' */
#define PH7_TK_AMPER     0x0200000 /* Ampersand '&' */
#define PH7_TK_EQUAL     0x0400000 /* Equal '=' */
#define PH7_TK_ARRAY_OP  0x0800000 /* Array operator '=>' */
#define PH7_TK_ELLIPSIS  0x1000000 /* Ellipsis '...' */
#define PH7_TK_OTHER     0x2000000 /* Other symbols */
#define PH7_TK_VOID_CAST 0x8000000 /* php 8.5's `(void)` cast, assembled by the lexer from the three
                                      * tokens the way every other cast operator is. It is NOT an
                                      * expression operator: php's grammar takes it only at the head
                                      * of an expression STATEMENT or of a `for` clause, so anywhere
                                      * else it stays an unrecognized token and the parser reports
                                      * php's `unexpected token "(void)"`. */
#define PH7_TK_UNTERM    0x10000000 /* The lexeme ran into the END OF THE INPUT without its closing
                                     * delimiter: an unterminated quote, heredoc or block comment.
                                     * php refuses each of those; this engine used to consume them
                                     * up to EOF and run the program. */
#define PH7_TK_FQNAME    0x20000000 /* A PH7_TK_OTHER whose text is a whole `\A\B` name standing where
                                    * php's grammar has no place for one (`A \B`): php's scanner made it
                                    * ONE T_NAME_FULLY_QUALIFIED token and its parse error names it so.
                                    * The lexer takes the whole name into the token for that message. */
#define PH7_TK_ALIAS_CAST 0x40000000 /* A cast written with one of php's four NON-CANONICAL spellings --
                                      * (integer), (boolean), (double), (binary). The lexer hands the
                                      * parser the canonical token text, so the alias is gone by the
                                      * time anything downstream could report it; this bit is what
                                      * remembers that the source said the other word, and the alias
                                      * is recoverable from the canonical name because each of the
                                      * four is the only alias of its target. */
#define PH7_TK_HOOK_CALL 0x80000000u /* The method NAME the `parent::$x::get()` rewrite minted
                                     * (__phl_hook_get_x): the one call site allowed to reach a
                                     * property hook's hidden method by name. A script spelling the
                                     * same name never carries it (see VmInstr::bRefSrc). */
#define PH7_TK_MEMBER_NAME 0x4000000 /* Reserved word used as a member NAME right after -> / ?-> / ::
                                      * (Enum::Null, C::Array, $o->list()): a plain identifier, never
                                      * the literal value — GenStateLoadLiteral skips its value conversion. */
/*
 * PHP keyword.
 * These words have special meaning in PHP. Some of them represent things which look like
 * functions, some look like constants, and so on, but they're not, really: they are language constructs.
 * You cannot use any of the following words as constants, class names, function or method names.
 * Using them as variable names is generally OK, but could lead to confusion.
 */
#define PH7_TKWRD_EXTENDS      1 /* extends */
#define PH7_TKWRD_ENDSWITCH    2 /* endswitch */
#define PH7_TKWRD_SWITCH       3 /* switch */
#define PH7_TKWRD_PRINT        4 /* print */
#define PH7_TKWRD_INTERFACE    5 /* interface */
#define PH7_TKWRD_ENDDEC       6 /* enddeclare */
#define PH7_TKWRD_DECLARE      7 /* declare */
/* The number '8' is reserved for PH7_TK_ID */
#define PH7_TKWRD_REQONCE      9 /* require_once */
#define PH7_TKWRD_REQUIRE      10 /* require */
#define PH7_TKWRD_ELIF         0x4000000 /* elseif: MUST BE A POWER OF TWO */
#define PH7_TKWRD_ELSE         0x8000000 /* else:  MUST BE A POWER OF TWO */
#define PH7_TKWRD_IF           13 /* if */
#define PH7_TKWRD_FINAL        14 /* final */
#define PH7_TKWRD_LIST         15 /* list */
#define PH7_TKWRD_STATIC       16 /* static */
#define PH7_TKWRD_CASE         17 /* case */
#define PH7_TKWRD_SELF         18 /* self */
#define PH7_TKWRD_FUNCTION     19 /* function */
#define PH7_TKWRD_NAMESPACE    20 /* namespace */
#define PH7_TKWRD_ENDIF        0x400000 /* endif: MUST BE A POWER OF TWO */
#define PH7_TKWRD_CLONE        0x80 /* clone: MUST BE A POWER OF TWO  */
#define PH7_TKWRD_NEW          0x100 /* new: MUST BE A POWER OF TWO  */
#define PH7_TKWRD_CONST        22 /* const */
#define PH7_TKWRD_THROW        23 /* throw */
#define PH7_TKWRD_USE          24 /* use */
#define PH7_TKWRD_ENDWHILE     0x800000 /* endwhile: MUST BE A POWER OF TWO */
#define PH7_TKWRD_WHILE        26 /* while */
#define PH7_TKWRD_EVAL         27 /* eval */
#define PH7_TKWRD_VAR          28 /* var */
#define PH7_TKWRD_ARRAY        0x200 /* array: MUST BE A POWER OF TWO */
#define PH7_TKWRD_ABSTRACT     29 /* abstract */
#define PH7_TKWRD_TRY          30 /* try */
#define PH7_TKWRD_AND          0x400 /* and: MUST BE A POWER OF TWO  */
#define PH7_TKWRD_DEFAULT      31 /* default */
#define PH7_TKWRD_CLASS        32 /* class */
#define PH7_TKWRD_AS           33 /* as */
#define PH7_TKWRD_CONTINUE     34 /* continue */
#define PH7_TKWRD_EXIT         35 /* exit */
#define PH7_TKWRD_DIE          36 /* die */
#define PH7_TKWRD_ECHO         37 /* echo */
#define PH7_TKWRD_GLOBAL       38 /* global */
#define PH7_TKWRD_IMPLEMENTS   39 /* implements */
#define PH7_TKWRD_INCONCE      40 /* include_once */
#define PH7_TKWRD_INCLUDE      41 /* include */
#define PH7_TKWRD_EMPTY        42 /* empty */
#define PH7_TKWRD_INSTANCEOF   0x800 /* instanceof: MUST BE A POWER OF TWO  */
#define PH7_TKWRD_ISSET        43 /* isset */
#define PH7_TKWRD_PARENT       44 /* parent */
#define PH7_TKWRD_PRIVATE      45 /* private */
#define PH7_TKWRD_ENDFOR       0x1000000 /* endfor: MUST BE A POWER OF TWO */
#define PH7_TKWRD_END4EACH     0x2000000 /* endforeach: MUST BE A POWER OF TWO */
#define PH7_TKWRD_FOR          48 /* for */
#define PH7_TKWRD_FOREACH      49 /* foreach */
#define PH7_TKWRD_OR           0x1000 /* or: MUST BE A POWER OF TWO  */
#define PH7_TKWRD_PROTECTED    50 /* protected */
#define PH7_TKWRD_DO           51 /* do */
#define PH7_TKWRD_PUBLIC       52 /* public */
#define PH7_TKWRD_CATCH        53 /* catch */
#define PH7_TKWRD_RETURN       54 /* return */
#define PH7_TKWRD_UNSET        0x2000 /* unset: MUST BE A POWER OF TWO  */
#define PH7_TKWRD_XOR          0x4000 /* xor: MUST BE A POWER OF TWO  */
#define PH7_TKWRD_BREAK        55 /* break */
#define PH7_TKWRD_GOTO         56 /* goto */
#define PH7_TKWRD_TRAIT        57 /* trait */
#define PH7_TKWRD_INSTEADOF    58 /* insteadof */
#define PH7_TKWRD_FINALLY      59 /* finally */
#define PH7_TKWRD_YIELD        60 /* yield */
#define PH7_TKWRD_FN           61 /* fn (PHP 7.4 arrow function) */
#define PH7_TKWRD_MATCH        62 /* match (PHP 8.0 match expression) */
#define PH7_TKWRD_BOOL         0x8000  /* bool:  MUST BE A POWER OF TWO */
#define PH7_TKWRD_INT          0x10000  /* int:   MUST BE A POWER OF TWO */
#define PH7_TKWRD_FLOAT        0x20000  /* float:  MUST BE A POWER OF TWO */
#define PH7_TKWRD_STRING       0x40000  /* string: MUST BE A POWER OF TWO */
#define PH7_TKWRD_OBJECT       0x80000 /* object: MUST BE A POWER OF TWO */
/* 0x100000 and 0x200000 are free: they were the PH7-ism 'eq'/'ne' string
 * comparison operators, removed so both stay usable as plain identifiers. */
/*
 * PHP-exact ENT_* flag values for the html-entity family. Single source of
 * truth: constant.c declares the PHP-visible ENT_* constants from these and
 * builtin.c implements the semantics against them. The low two bits are the
 * quote bits (ENT_QUOTES = both, ENT_COMPAT = double only, ENT_NOQUOTES = 0)
 * and bits 16|32 select the doctype — composites, not independent flags.
 */
#define PH7_ENT_QUOTE_SINGLE 0x01 /* encode/decode ' */
#define PH7_ENT_QUOTE_DOUBLE 0x02 /* encode/decode " (== ENT_COMPAT) */
#define PH7_ENT_QUOTES       (PH7_ENT_QUOTE_DOUBLE|PH7_ENT_QUOTE_SINGLE)
#define PH7_ENT_IGNORE       0x04 /* drop invalid UTF-8 units */
#define PH7_ENT_SUBSTITUTE   0x08 /* invalid UTF-8 unit -> U+FFFD */
#define PH7_ENT_DOC_MASK     0x30 /* doctype selector */
#define PH7_ENT_DOC_HTML401  0x00
#define PH7_ENT_DOC_XML1     0x10
#define PH7_ENT_DOC_XHTML    0x20
#define PH7_ENT_DOC_HTML5    0x30
#define PH7_ENT_DISALLOWED   0x80 /* substitute doctype-disallowed codepoints */
/* The shared default for all five builtins (php 8.1+): ENT_QUOTES|ENT_SUBSTITUTE|ENT_HTML401. */
#define PH7_ENT_DEFAULT      (PH7_ENT_QUOTES|PH7_ENT_SUBSTITUTE|PH7_ENT_DOC_HTML401)
/* JSON encoding/decoding related definition */
enum json_err_code{
	JSON_ERROR_NONE = 0,  /* No error has occurred. */
	JSON_ERROR_DEPTH,     /* The maximum stack depth has been exceeded.  */
	JSON_ERROR_STATE_MISMATCH, /* Occurs with underflow or with the modes mismatch.  */
	JSON_ERROR_CTRL_CHAR, /* Control character error, possibly incorrectly encoded.  */
	JSON_ERROR_SYNTAX,    /* Syntax error. */
	JSON_ERROR_UTF8,      /* Malformed UTF-8 characters */
	JSON_ERROR_RECURSION, /* A container already being encoded shows up inside itself (php value 6) */
	JSON_ERROR_INF_OR_NAN = 7, /* Inf or NaN given to json_encode (php value) */
	JSON_ERROR_UNSUPPORTED_TYPE = 8, /* A resource given to json_encode (php value) */
	JSON_ERROR_INVALID_PROPERTY_NAME = 9, /* Object-mode decode of a property name with a
	                                       * LEADING NUL byte — php reserves that prefix for
	                                       * mangled private/protected names (php value) */
	JSON_ERROR_UTF16 = 10, /* Unpaired UTF-16 surrogate in a \uXXXX escape (php value) */
	JSON_ERROR_NON_BACKED_ENUM = 11 /* Non-backed enum given to json_encode (php 8.1 value) */
};
/* The following constants can be combined to form options for json_encode(). */
#define	JSON_HEX_TAG           0x01  /* All < and > are converted to \u003C and \u003E. */
#define JSON_HEX_AMP           0x02  /* All &s are converted to \u0026. */
#define JSON_HEX_APOS          0x04  /* All ' are converted to \u0027. */
#define JSON_HEX_QUOT          0x08  /* All " are converted to \u0022. */
#define JSON_FORCE_OBJECT      0x10  /* Outputs an object rather than an array */
#define JSON_NUMERIC_CHECK     0x20  /* Encodes numeric strings as numbers. */
#define JSON_PRETTY_PRINT      0x80  /* Use whitespace in returned data to format it.*/
#define JSON_UNESCAPED_SLASHES 0x40  /* Don't escape '/' */
#define JSON_UNESCAPED_UNICODE 0x100 /* Emit multibyte UTF-8 raw instead of \uXXXX */
#define JSON_PARTIAL_OUTPUT_ON_ERROR 0x200 /* Substitute (0 / null / "") for an unencodable
                                            * piece and record the error instead of failing */
#define JSON_PRESERVE_ZERO_FRACTION  0x400 /* A float with no fractional digits prints ".0"
                                            * (1.0 encodes as "1.0", not "1") */
#define JSON_UNESCAPED_LINE_TERMINATORS 0x800 /* ...U+2028/U+2029 included */
#define JSON_INVALID_UTF8_IGNORE     0x100000 /* Drop ill-formed UTF-8 instead of failing */
#define JSON_INVALID_UTF8_SUBSTITUTE 0x200000 /* ...replace it with U+FFFD */
#define JSON_THROW_ON_ERROR    0x400000 /* Throw JsonException on encode/decode error */
/* DECODE flags: php numbers the decode options in their own space, so each shares a
 * bit with an encode flag exactly as php's JSON_BIGINT_AS_STRING shares 2 with
 * JSON_HEX_AMP (and JSON_OBJECT_AS_ARRAY shares 1 with JSON_HEX_TAG). */
#define JSON_OBJECT_AS_ARRAY   0x01
#define JSON_BIGINT_AS_STRING  0x02
/*
 * extract() $flags — php's ENUM (ext/standard/php_array.h), not a bitmask.
 * PH7 exposed a legacy power-of-two bitmask here (1/2/4/8/16/32/64), which
 * changed the meaning of valid php source: extract($a,1) is EXTR_SKIP in php
 * but was EXTR_OVERWRITE in PHL, and EXTR_PREFIX_ALL printed 8 instead of 3.
 * The values below ARE php's, and vm_builtin_extract() dispatches on
 * (flags & 0xff) exactly like php does.
 */
#define PH7_EXTR_OVERWRITE        0
#define PH7_EXTR_SKIP             1
#define PH7_EXTR_PREFIX_SAME      2
#define PH7_EXTR_PREFIX_ALL       3
#define PH7_EXTR_PREFIX_INVALID   4
#define PH7_EXTR_PREFIX_IF_EXISTS 5
#define PH7_EXTR_IF_EXISTS        6
#define PH7_EXTR_REFS             0x100 /* php's by-reference extraction (rides above the mode) */
/*
 * pathinfo() $flags, glob() $flags and parse_ini_*() $scanner_mode — php's VALUES.
 *
 * Each of these was a PH7 invention (pathinfo counted 1/2/3/4 where php's are POWERS
 * OF TWO, glob used its own 1..64 ladder, and the ini scanner started at 1), which
 * changes the meaning of valid php source: `PATHINFO_DIRNAME|PATHINFO_BASENAME` is 3
 * in both engines but PHL read 3 as PATHINFO_EXTENSION, a script passing php's literal
 * 64 to json_encode() got JSON_BIGINT_AS_STRING instead of JSON_UNESCAPED_SLASHES, and
 * INI_SCANNER_RAW (php 1) selected nothing.
 *
 * The GLOB_* values are php 8.5's OWN portable set (main/php_glob.h, new in 8.5), which
 * a default build uses on every platform including MSVC — the bundled branch is taken
 * unless the POSIX build is configured with --enable-system-glob (off by default), and
 * the win32 build has no such option. Do NOT read them off the host <glob.h>: glibc's
 * ladder is different (MARK 2, NOSORT 4, BRACE 1024, ONLYDIR 8192), and so was php's
 * own pre-8.5 win32/glob.h (NOESCAPE 0x2000). PATHINFO_*, INI_SCANNER_* and JSON_* are
 * plain #defines in ext/standard and ext/json, never platform-conditional.
 */
#define PH7_PATHINFO_DIRNAME    1
#define PH7_PATHINFO_BASENAME   2
#define PH7_PATHINFO_EXTENSION  4
#define PH7_PATHINFO_FILENAME   8
#define PH7_PATHINFO_ALL        (PH7_PATHINFO_DIRNAME|PH7_PATHINFO_BASENAME|\
                                 PH7_PATHINFO_EXTENSION|PH7_PATHINFO_FILENAME)
#define PH7_GLOB_ERR            0x0004
#define PH7_GLOB_MARK           0x0008
#define PH7_GLOB_NOCHECK        0x0010
#define PH7_GLOB_NOSORT         0x0020
#define PH7_GLOB_BRACE          0x0080
#define PH7_GLOB_NOESCAPE       0x1000
#define PH7_GLOB_ONLYDIR        0x40000000
#define PH7_INI_SCANNER_NORMAL  0
#define PH7_INI_SCANNER_RAW     1
#define PH7_INI_SCANNER_TYPED   2
/* php's INI_SCANNER_TYPED is 2 — not defined here because PHL does not register the
 * constant (nor honour any scanner mode yet); it is tracked with the missing JSON_*. */
/*
 * Each parsed URI is recorded and stored in an instance of the following structure.
 */
typedef struct SyhttpUri SyhttpUri;
struct SyhttpUri
{
	SyString sHost;     /* Hostname or IP address */
	SyString sPort;     /* Port number */
	SyString sPath;     /* Mandatory resource path passed verbatim (Not decoded) */
	SyString sQuery;    /* Query part */
	SyString sFragment; /* Fragment part */
	SyString sScheme;   /* Scheme */
	SyString sUser;     /* Username */
	SyString sPass;     /* Password */
	SyString sRaw;      /* Raw URI */
};
/*
 * An instance of the following structure is used to record all MIME headers seen
 * during a HTTP interaction.
 */
typedef struct SyhttpHeader SyhttpHeader;
struct SyhttpHeader
{
	SyString sName;    /* Header name [i.e:"Content-Type","Host","User-Agent"]. NOT NUL TERMINATED */
	SyString sValue;   /* Header values [i.e: "text/html"]. NOT NUL TERMINATED */
};
/*
 * Supported HTTP methods.
 */
#define HTTP_METHOD_GET  1 /* GET */
#define HTTP_METHOD_HEAD 2 /* HEAD */
#define HTTP_METHOD_POST 3 /* POST */
#define HTTP_METHOD_PUT  4 /* PUT */
#define HTTP_METHOD_OTHR 5 /* Other HTTP methods [i.e: DELETE,TRACE,OPTIONS...]*/
/*
 * Supported HTTP protocol version.
 */
#define HTTP_PROTO_10 1 /* HTTP/1.0 */
#define HTTP_PROTO_11 2 /* HTTP/1.1 */
/* memobj.c function prototypes */
/*
 * Bound on how deep var_dump()/print_r()/var_export() will walk. php has NO limit:
 * it recurses until the process runs out of memory (a 10,000-level array dumps 300 MB
 * and a 100,000-level one dies on the allocator, not on a depth). PHL walks the same
 * tree on the same C stack, so it needs one — this is a backstop for pathological
 * FINITE nesting, not a cycle guard: a container that is its own descendant is caught
 * by PH7_MemObjDumpIsRecursive() and rendered as php's *RECURSION*. Matches
 * SERIALIZE_MAX_DEPTH, the bound the serializer walk has always used, and the one
 * var_export has carried since it was written. Costs ~250 bytes of C stack per level,
 * so a host that hands the engine less than ~2 MB of stack wants a lower one.
 */
#define PH7_DUMP_MAX_DEPTH 4096
PH7_PRIVATE sxi32 PH7_MemObjDump(SyBlob *pOut,ph7_value *pObj,int ShowType,int nTab,int nDepth,int isRef);
PH7_PRIVATE int PH7_MemObjDumpIsRecursive(ph7_value *pObj);
PH7_PRIVATE const char * PH7_MemObjTypeDump(ph7_value *pVal);
PH7_PRIVATE sxi32 PH7_MemObjAdd(ph7_value *pObj1,ph7_value *pObj2,int bAddStore);
/*
 * Bound on how deep PH7_MemObjCmp() will walk. Like PH7_DUMP_MAX_DEPTH this is a
 * backstop for pathological FINITE nesting, NOT the cycle guard: a container that is
 * its own descendant is caught by HASHMAP_COMPARING / VM_INSTANCE_COMPARING, php's own
 * mechanism. php has no depth limit here either -- it compares a 200-level graph and
 * dies on the C stack, not on a count -- so this only has to sit above anything real.
 * Each array level spends TWO counts (PH7_HashmapCmp, then HashmapNodeCmp) and roughly
 * 400 bytes of C stack, so 4096 needs under 1 MB.
 */
#define PH7_CMP_MAX_DEPTH 4096
PH7_PRIVATE sxi32 PH7_MemObjCmp(ph7_value *pObj1,ph7_value *pObj2,int bStrict,int iNest);
PH7_PRIVATE sxi32 PH7_MemObjInitFromString(ph7_vm *pVm,ph7_value *pObj,const SyString *pVal);
PH7_PRIVATE sxi32 PH7_MemObjInitFromArray(ph7_vm *pVm,ph7_value *pObj,ph7_hashmap *pArray);
PH7_PRIVATE sxi32 PH7_MemObjInitFromReal(ph7_vm *pVm,ph7_value *pObj,ph7_real rVal);
PH7_PRIVATE sxi32 PH7_MemObjInitFromInt(ph7_vm *pVm,ph7_value *pObj,sxi64 iVal);
PH7_PRIVATE sxi32 PH7_MemObjInitFromBool(ph7_vm *pVm,ph7_value *pObj,sxi32 iVal);
PH7_PRIVATE sxi32 PH7_MemObjInit(ph7_vm *pVm,ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjStringAppend(ph7_value *pObj,const char *zData,sxu32 nLen);
#if 0
/* Not used in the current release of the PH7 engine */
PH7_PRIVATE sxi32 PH7_MemObjStringFormat(ph7_value *pObj,const char *zFormat,va_list ap);
#endif
PH7_PRIVATE sxi32 PH7_MemObjStore(ph7_value *pSrc,ph7_value *pDest);
/*
 * The components php's parse_url() answers, and the split that produces them.
 * Shared with filter_var()'s FILTER_VALIDATE_URL, which php builds on the same
 * parse (a component that is ABSENT is what its b* flag reports; an empty one
 * is present-and-empty).
 */
typedef struct VmUrlParts VmUrlParts;
struct VmUrlParts
{
	SyString sScheme,sUser,sPass,sHost,sPath,sQuery,sFragment;
	int iPort;     /* Resolved port, meaningful only when bPort is set */
	sxu8 bScheme,bUser,bPass,bHost,bPort,bPath,bQuery,bFragment;
};
PH7_PRIVATE int PH7_VmUrlSplit(const char *z,int n,VmUrlParts *pOut);
/*
 * PHL_VALUE_CENSUS -- the value-primitive census (memobj.c has the
 * instrument and build-aux/valuecensus.sh drives it). Off in every shipping build.
 *
 * PHL_VC_DOOR is what makes a row a call SITE: the two hot doors below are inlined
 * in the build that ships, and __builtin_return_address(0) inside an INLINED function
 * names the caller's caller. Under the census they are compiled out of line, so a row
 * is the line that called. `unused` is on it because a translation unit that never
 * calls the door would otherwise warn -- gcc refuses `inline` and `noinline` together,
 * so the usual static-inline exemption is not available here.
 *
 * PHL_VCENSUS_CALLER lifts every row one frame -- the hashcensus -c convention, and
 * the same warning applies: it needs -fno-omit-frame-pointer, and it is how a row that
 * is a whole subsystem funnelled through one line gets decomposed.
 */
#if defined(PHL_VALUE_CENSUS)
#define PHL_VC_RELEASE 0
#define PHL_VC_LOAD    1
#define PHL_VC_STORE   2
#define PHL_VC_INIT    3
#define PHL_VC_KINDS   4
PH7_PRIVATE void PH7_ValueCensusNote(void *pSite,sxu32 iKind,int bWork);
#if defined(PHL_VCENSUS_CALLER)
#define PHL_VCENSUS_SITE() __builtin_return_address(1)
#else
#define PHL_VCENSUS_SITE() __builtin_return_address(0)
#endif
#define PHL_VC_NOTE(K,W) PH7_ValueCensusNote(PHL_VCENSUS_SITE(),(K),(W))
#define PHL_VC_DOOR static __attribute__((noinline,unused))
#else
#define PHL_VC_NOTE(K,W) ((void)0)
#define PHL_VC_DOOR SX_STATIC_INLINE
#endif
/* Take/drop the reference a ph7_value holds on a stream handle. Both accept ANY
 * resource pointer and do nothing unless it is a live io_private -- see nValRef. */
PH7_PRIVATE int PH7_StreamValueRef(void *pResource);
PH7_PRIVATE void PH7_StreamValueUnref(void *pResource);
/*
 * Load an ALIASING copy of a value: the destination gets the scalar half verbatim, one
 * more reference on a container, and a READ-ONLY view of the source's string bytes. It is
 * how a variable, an element and a property all reach the operand stack, and it is the
 * engine's second-most-called function -- 1.34 BILLION times on the ecosystem gate's phpcs
 * step (counted), from only 62 call sites.
 *
 * Inline for the same reason SySetAt, PH7_MemObjAt and PH7_MemObjRelease are: the body is
 * a dozen instructions and it lived in memobj.c while every hot caller lived elsewhere, so
 * with no LTO every one of those 1.34 billion was a real call. Sixty-two sites is a cheap
 * place to spend that.
 *
 * The destination's blob is released first because a Load OVERWRITES it. On the workload of
 * record that branch was taken **0 times in 1.34 billion** -- the destination is nearly
 * always a fresh operand slot -- so it stays a call rather than more inline bytes.
 */
PHL_VC_DOOR sxi32 PH7_MemObjLoad(ph7_value *pSrc,ph7_value *pDest)
{
	PHL_VC_NOTE(PHL_VC_LOAD,(pSrc->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) != 0);
	PH7_MEMOBJ_COPY_SCALAR(pDest,pSrc);
	/* D1 commit 2: a MEMOBJ_AUX_DEFPATH carrier OWNS its heap descriptor via x.pOther, and
	 * PH7_MemObjRelease frees it exactly once. An aliasing Load copies iFlags+x.pOther
	 * verbatim, so a Load-duplicated carrier would let two slots free the same descriptor.
	 * Carriers are transient (produced by LOAD_IDX/MEMBER, consumed at OP_CALL) and are never
	 * Load-copied today; strip the flag defensively so the invariant can't be violated. */
	pDest->iFlags &= ~MEMOBJ_AUX_DEFPATH;
	if( pSrc->iFlags & MEMOBJ_HASHMAP ){
		/* Increment reference count */
		((ph7_hashmap *)pSrc->x.pOther)->iRef++;
	}else if( pSrc->iFlags & MEMOBJ_OBJ ){
		/* Increment reference count */
		((ph7_class_instance *)pSrc->x.pOther)->iRef++;
	}else if( pSrc->iFlags & MEMOBJ_STREAMRES ){
		/* One more holder of the stream handle: php closes a stream when its
		 * last value goes, and this door is how a variable reaches the stack. */
		PH7_StreamValueRef(pSrc->x.pOther);
	}
	if( SyBlobLength(&pDest->sBlob) > 0 ){
		SyBlobRelease(&pDest->sBlob);
	}
	if( SyBlobLength(&pSrc->sBlob) > 0 ){
		SyBlob *pOwn = &pSrc->sBlob;
		SyBlobReadOnly(&pDest->sBlob,SyBlobData(pOwn),SyBlobLength(pOwn));
		if( (pOwn->nFlags & (SXBLOB_RDONLY|SXBLOB_STATIC)) == 0 && pOwn->mByte > pOwn->nByte ){
			/* The owner is alive NOW and has room: terminate it here, once, so the
			 * view never has to copy itself to become a C string (SXBLOB_NULTERM). */
			((char *)pOwn->pBlob)[pOwn->nByte] = 0;
			pDest->sBlob.nFlags |= SXBLOB_NULTERM;
		}else if( (pOwn->nFlags & (SXBLOB_RDONLY|SXBLOB_NULTERM)) == (SXBLOB_RDONLY|SXBLOB_NULTERM) ){
			pDest->sBlob.nFlags |= SXBLOB_NULTERM;   /* a view of a terminated view */
		}
	}
	return SXRET_OK;
}
PH7_PRIVATE ph7_value * PH7_ValuePeek(ph7_value *pVal,ph7_value *pScratch);
PH7_PRIVATE sxi64 PH7_ValuePeekInt64(ph7_value *pVal);
#ifndef PH7_OMIT_FLOATING_POINT
PH7_PRIVATE ph7_real PH7_ValuePeekReal(ph7_value *pVal);
#endif
PH7_PRIVATE int PH7_ValuePeekBool(ph7_value *pVal);
PH7_PRIVATE sxi32 PH7_MemObjReleaseSlow(ph7_value *pObj);
/*
 * Drop whatever a value owns. THE most-called function in the engine: 2.72 billion
 * times on the ecosystem gate's phpcs step, out of ~4.5 billion calls into the four
 * value primitives together (counted).
 *
 * 43.1% of those calls -- 1.17 billion of them -- had NOTHING TO DO, and this test is
 * why they no longer make the call. A value already typed MEMOBJ_NULL owns no hashmap,
 * no instance, and no string (the slow path's own `(iFlags & MEMOBJ_NULL) == 0` guard is
 * what skips SyBlobRelease, so a NULL value's blob is not released today either). What
 * IS still owned by a NULL-typed value is one of the three AUX carriers, each of which
 * holds a heap descriptor this is the universal free site for -- so they are the mask,
 * and they must stay in it: a `??=` peek, a __call carrier and a deferred-path lvalue
 * are all NULL-typed by construction.
 *
 * Inline because the body it guards is three flag tests and a return for nearly half of
 * those 2.72 billion calls, and the call and return around them cost more than they do.
 * The same reason SySetAt and PH7_MemObjAt are inline.
 */
#define MEMOBJ_AUX_OWNED (MEMOBJ_AUX_COALSTROFF|MEMOBJ_AUX_MAGICCALL|MEMOBJ_AUX_DEFPATH)
/*
 * The two markers that describe a value's place in ONE array literal under construction --
 * "this key is ABSENT, auto-index it" and "this value is a SPREAD source" -- and that mean
 * nothing once the LOAD_MAP they were written for has read them.
 *
 * They are the only flags whose lifetime is shorter than their slot's, and MemObjSetType
 * keeps every AUX bit, so without this they SURVIVED the pop: a constant pushed onto a slot
 * that had last held an absent-key nil came out marked absent, and `[E_USER_ERROR => 'x',
 * E_USER_WARNING => 'y']` built `[256 => 'x', 257 => 'y']` -- a wrong array, silently.
 * Cleared at the release every pop routes through, which is why they belong in the fast
 * path's mask: a marked slot must not take its "owns nothing" return.
 *
 * A deferred plain-variable argument's marker is the third: it BORROWS the name, and dies
 * with the call it was loaded for. A call whose argument list threw after it -- `f($u, t())`,
 * or a named argument refused at its send -- never reached the resolver that clears it, so
 * the slot kept it, and the next array pushed there (`new ArrayObject([])`) was read back
 * as a variable NAME: a garbage `Undefined variable` and a NULL hashmap.
 */
#define MEMOBJ_AUX_STACKMARK (MEMOBJ_AUX_NOKEY|MEMOBJ_AUX_SPREAD|MEMOBJ_AUX_DEFERRED)
PHL_VC_DOOR sxi32 PH7_MemObjRelease(ph7_value *pObj)
{
	PHL_VC_NOTE(PHL_VC_RELEASE,
		(pObj->iFlags & (MEMOBJ_NULL|MEMOBJ_AUX_OWNED|MEMOBJ_AUX_STACKMARK)) != MEMOBJ_NULL);
	if( (pObj->iFlags & (MEMOBJ_NULL|MEMOBJ_AUX_OWNED|MEMOBJ_AUX_STACKMARK)) == MEMOBJ_NULL ){
		return SXRET_OK;   /* Owns nothing -- 43.1% of every release the engine makes */
	}
	return PH7_MemObjReleaseSlow(pObj);
}
PH7_PRIVATE sxi32 PH7_MemObjToNumeric(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjStringIncrement(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjTryInteger(ph7_value *pObj);
PH7_PRIVATE ProcMemObjCast PH7_MemObjCastMethod(sxi32 iFlags);
PH7_PRIVATE int PH7_MemObjStringIsNumeric(ph7_value *pValue);
PH7_PRIVATE int PH7_MemObjStringNumericPrefix(ph7_value *pValue,const char **pzTail);
PH7_PRIVATE sxi32 PH7_MemObjIsNumeric(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjIsEmpty(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToHashmap(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToObject(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToString(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToStringUV(ph7_value *pObj);
PH7_PRIVATE int PH7_MemObjIsNotStringable(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToNull(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToReal(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToInteger(ph7_value *pObj);
PH7_PRIVATE sxi32 PH7_MemObjToBool(ph7_value *pObj);
PH7_PRIVATE void PH7_MemObjNanCoercionWarn(ph7_value *pObj,const char *zType);
PH7_PRIVATE int PH7_RealFitsInt64(double r);
PH7_PRIVATE sxi64 PH7_RealToInt64(double r);
PH7_PRIVATE void PH7_RealWarnIntCast(ph7_vm *pVm,double r);
PH7_PRIVATE void PH7_MemObjWarnIntCast(ph7_value *pObj);
PH7_PRIVATE sxi64 PH7_TokenValueToInt64(SyString *pData);
/* lex.c function prototypes */
PH7_PRIVATE sxi32 PH7_TokenizeRawText(const char *zInput,sxu32 nLen,SySet *pOut,sxu32 nBaseLine,int bShortTags);
PH7_PRIVATE sxi32 PH7_TokenizePHP(const char *zInput,sxu32 nLen,sxu32 nLineStart,SySet *pOut,SySet *pTrivia);
/* vm.c function prototypes */
PH7_PRIVATE void PH7_VmReleaseContextValue(ph7_context *pCtx,ph7_value *pValue);
PH7_PRIVATE sxi32 PH7_VmInitFuncState(ph7_vm *pVm,ph7_vm_func *pFunc,const char *zName,sxu32 nByte,
	sxi32 iFlags,void *pUserData);
PH7_PRIVATE sxi32 PH7_VmInstallUserFunction(ph7_vm *pVm,ph7_vm_func *pFunc,SyString *pName);
PH7_PRIVATE SyHashEntry * PH7_VmGetUserFunction(ph7_vm *pVm,const void *pName,sxu32 nByte,int bEngineName);
PH7_PRIVATE SyHashEntry * PH7_VmGetHostFunction(ph7_vm *pVm,const void *pName,sxu32 nByte,int bEngineName);
PH7_PRIVATE void PH7_VmMarkLanguageConstructs(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmNameIsInternalFunc(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE SyHashEntry * PH7_VmCallSiteAnswer(ph7_vm *pVm,VmInstr *pInstr,const SyString *pName,int bEngineName,int *pbHost);
PH7_PRIVATE void PH7_VmCallSiteRecord(ph7_vm *pVm,VmInstr *pInstr,const SyString *pName,int bEngineName,int bHost,SyHashEntry *pEntry);
PH7_PRIVATE void PH7_VmCallSiteReleaseChunk(ph7_vm *pVm,SySet *pByteCode);
PH7_PRIVATE void PH7_VmReleaseChunkArgMaps(ph7_vm *pVm,SySet *pByteCode);
PH7_PRIVATE SyHashEntry * PH7_VmConstSiteAnswer(ph7_vm *pVm,VmInstr *pInstr);
PH7_PRIVATE void PH7_VmConstSiteRecord(ph7_vm *pVm,VmInstr *pInstr,SyHashEntry *pEntry);
PH7_PRIVATE sxi32 PH7_VmCreateClassInstanceFrame(ph7_vm *pVm,ph7_class_instance *pObj);
PH7_PRIVATE ph7_value * PH7_VmCreateDynamicAttr(ph7_vm *pVm,ph7_class_instance *pThis,const char *zName,sxu32 nName,VmClassAttr **ppAttr);
PH7_PRIVATE sxi32 PH7_VmRefObjRemove(ph7_vm *pVm,sxu32 nIdx,SyHashEntry *pEntry,ph7_hashmap_node *pMapEntry);
PH7_PRIVATE sxi32 PH7_VmRefObjInstall(ph7_vm *pVm,sxu32 nIdx,SyHashEntry *pEntry,ph7_hashmap_node *pMapEntry,sxi32 iFlags);
PH7_PRIVATE sxi32 PH7_VmPushFilePath(ph7_vm *pVm,const char *zPath,int nLen,sxu8 bMain,sxi32 *pNew);
PH7_PRIVATE int PH7_VmIncludePathSep(void);
PH7_PRIVATE void PH7_VmSetIncludePath(ph7_vm *pVm,const char *zPath,sxu32 nByte);
PH7_PRIVATE void PH7_VmApplyEngineIni(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmGetIncludePath(ph7_vm *pVm,SyBlob *pOut);
PH7_PRIVATE int PH7_VmExecutingDir(ph7_vm *pVm,SyString *pOut);
PH7_PRIVATE sxi32 PH7_VmIncludeWrapperResolve(ph7_context *pCtx,const char *zFile,int nFile,SyBlob *pOut,int bForInclude);
PH7_PRIVATE ph7_class * PH7_VmExtractClass(ph7_vm *pVm,const char *zName,sxu32 nByte,sxi32 iLoadable,sxi32 iNest);
PH7_PRIVATE ph7_class * PH7_VmLookupClass(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE ph7_class * PH7_VmNearlyLinkedClass(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE const char * PH7_VmInternName(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE sxi32 PH7_ClassObligeNearUsed(ph7_vm *pVm,ph7_class *pNear);
PH7_PRIVATE sxi32 PH7_VmParseCheck(ph7_context *pCtx,const char *zCode,sxu32 nCode);
PH7_PRIVATE int VmAttrIsStrict(ph7_attribute *pAttr);
PH7_PRIVATE sxu32 PH7_VmAutoloadValidPos(ph7_vm *pVm,sxu32 nPos);
PH7_PRIVATE sxu32 PH7_VmAutoloadNextPos(ph7_vm *pVm,sxu32 nPos);
PH7_PRIVATE char * PH7_VmAutoloadHoldLinking(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE void PH7_VmAutoloadReleaseLinking(ph7_vm *pVm,char *zKey,sxu32 nByte);
PH7_PRIVATE const char * PH7_GenAttrClassRefusal(const char *zAttr,sxi32 iFlags);
PH7_PRIVATE void PH7_VmHideClasses(ph7_vm *pVm,sxu32 nMark);
PH7_PRIVATE sxi32 PH7_VmDeclareHiddenClass(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE sxi32 PH7_VmDeclFatal(ph7_vm *pVm,ph7_class *pClass);
/* One link-time deprecation kept for the declaration point (ph7_class::pDeclDiag). */
typedef struct ph7_decl_diag ph7_decl_diag;
struct ph7_decl_diag
{
	ph7_decl_diag *pNext;
	sxu32 nLine;
	ph7_class *pTrait; /* a #[\Deprecated] trait's use: E_USER_DEPRECATED, its attribute's
	                    * "since"/message clauses appended when said; 0 for E_DEPRECATED */
	sxi32 iSev;        /* 0: a deprecation; 128: php's one link-time E_COMPILE_WARNING (a
	                    * trait method an `as final` leaves private and final) */
	char zMsg[1];
};
PH7_PRIVATE sxi32 PH7_GenTraitDeprecation(ph7_gen_state *pGen,ph7_class *pUser,ph7_class *pTrait);
PH7_PRIVATE void PH7_VmDeprecatedAttrNotice(ph7_vm *pVm,SySet *pAttrs,const char *zBase);
PH7_PRIVATE void PH7_VmDeprecatedAttrClauses(ph7_vm *pVm,SySet *pAttrs,SyBlob *pOut);
PH7_PRIVATE void PH7_VmFlushDeclDiag(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE SyHashEntry * PH7_VmClassEntry(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE void PH7_VmClassNameAnchor(const char **pzName,sxu32 *pnByte);
PH7_PRIVATE sxi32 PH7_VmMaterializeClassConst(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE ph7_class * PH7_VmTriggerAutoload(ph7_vm *pVm,const char *zName,sxu32 nByte,sxi32 iLoadable);
PH7_PRIVATE sxi32 PH7_VmRegisterConstant(ph7_vm *pVm,const SyString *pName,ProcConstant xExpand,void *pUserData);
PH7_PRIVATE sxi32 PH7_VmRegisterConstantEx(ph7_vm *pVm,const SyString *pName,ProcConstant xExpand,
	void *pUserData,const SyString *pFile,sxu32 nLine,int bUser);
PH7_PRIVATE sxi32 PH7_VmInstallForeignFunction(ph7_vm *pVm,const SyString *pName,ProchHostFunction xFunc,void *pUserData);
/* Builds a ph7_user_func WITHOUT registering it as a global name. The native-class
 * builder uses it for method bodies, which are reachable only through their class. */
PH7_PRIVATE sxi32 PH7_NewForeignFunction(ph7_vm *pVm,const SyString *pName,ProchHostFunction xFunc,
	void *pUserData,ph7_user_func **ppOut);
PH7_PRIVATE sxi32 PH7_VmInstallClass(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE void PH7_VmUnitDeclEnd(ph7_vm *pVm,sxu32 nMark,int bFailed);
PH7_PRIVATE sxi32 PH7_VmBlobConsumer(const void *pSrc,unsigned int nLen,void *pUserData);
PH7_PRIVATE ph7_value * PH7_ReserveMemObj(ph7_vm *pVm);
PH7_PRIVATE ph7_value * PH7_ReserveConstObj(ph7_vm *pVm,sxu32 *pIndex);
PH7_PRIVATE sxi32 PH7_VmOutputConsume(ph7_vm *pVm,SyString *pString);
PH7_PRIVATE sxi32 PH7_VmOutputConsumeAp(ph7_vm *pVm,const char *zFormat,va_list ap);
PH7_PRIVATE sxi32 PH7_VmThrowErrorAp(ph7_vm *pVm,SyString *pFuncName,sxi32 iErr,const char *zFormat,va_list ap);
PH7_PRIVATE sxi32 PH7_VmThrowError(ph7_vm *pVm,SyString *pFuncName,sxi32 iErr,const char *zMessage);
PH7_PRIVATE sxi32 PH7_VmMemoryError(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_ContextMemoryError(ph7_context *pCtx);
PH7_PRIVATE sxu32 PH7_VmResourceId(ph7_vm *pVm,void *pRes);
PH7_PRIVATE void PH7_VmResourceIdStdio(ph7_vm *pVm,void *pRes,sxu32 nId);
PH7_PRIVATE int PH7_VmDeleteConstant(ph7_vm *pVm,const char *zName);
PH7_PRIVATE void PH7_VmResourceBorn(ph7_vm *pVm,void *pRes);
PH7_PRIVATE void PH7_VmResourceOpened(ph7_vm *pVm,const ph7_io_stream *pStream,void *pHandle);
PH7_PRIVATE void PH7_VmResourceUnopened(ph7_vm *pVm,void *pHandle);
PH7_PRIVATE void PH7_VmResourceSkip(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmResourceBindId(ph7_vm *pVm,void *pRes,sxu32 nId);
PH7_PRIVATE void PH7_StreamFactoryHanded(void *pRes);
PH7_PRIVATE void PH7_VfsStatChanged(void);
PH7_PRIVATE sxu32 PH7_VfsStatEpoch(void);
PH7_PRIVATE void PH7_VmResourceForget(ph7_vm *pVm,void *pRes);
PH7_PRIVATE int PH7_StreamOpenIds(const ph7_io_stream *pStream,void *pHandle);
PH7_PRIVATE sxi32 PH7_VmThrowException(ph7_context *pCtx,const char *zClass,const char *zFormat,...);
PH7_PRIVATE sxi32 PH7_VmThrowExceptionCode(ph7_context *pCtx,const char *zClass,sxi32 iCode,const char *zFormat,...);
PH7_PRIVATE sxi32 PH7_VmThrowExceptionPrev(ph7_context *pCtx,ph7_class_instance *pPrev,const char *zClass,const char *zFormat,...);
PH7_PRIVATE sxi32 PH7_VmThrowHeldInstance(ph7_vm *pVm,ph7_class_instance *pExc);
PH7_PRIVATE sxi32 PH7_VmThrowInstance(ph7_context *pCtx,ph7_class_instance *pExc);
PH7_PRIVATE VmNativeCall * PH7_VmHoldingCall(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmHoldException(ph7_vm *pVm,VmNativeCall *pNat,ph7_class_instance *pExc);
PH7_PRIVATE void PH7_MemObjToStringHeld(ph7_vm *pVm,ph7_value *pVal);
PH7_PRIVATE sxi32 VmHostFuncThrowRc(ph7_context *pCtx,sxi32 rc);
PH7_PRIVATE sxi32 PH7_VmThrowArrayNextIndexError(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmThrowGlobalsAppendError(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInstallGlobalVar(ph7_vm *pVm,const char *zName,sxu32 nByte,ph7_value *pValue,sxu32 nRefIdx);
PH7_PRIVATE sxi32 PH7_VmThrowExceptionTrace(ph7_context *pCtx,const char *zClass,const char *zFormat,...);
PH7_PRIVATE sxi32 PH7_VmDump(ph7_vm *pVm,ProcConsumer xConsumer,void *pUserData);
PH7_PRIVATE sxi32 PH7_VmInstallDateTime(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmErrorLogToFile(ph7_vm *pVm,const char *zMsg,sxu32 nMsg);
/* `display_errors` destinations -- php's PHP_DISPLAY_ERRORS_* numbering, which is
 * observable: the directive accepts the numbers as well as the words, so `2` is
 * the error stream and `1` the program output. */
#define PH7_DISPLAY_ERRORS_OFF    0
#define PH7_DISPLAY_ERRORS_STDOUT 1
#define PH7_DISPLAY_ERRORS_STDERR 2
PH7_PRIVATE int PH7_VmDisplayErrorsMode(const char *zVal,sxu32 nVal);
#ifndef PH7_DISABLE_BUILTIN_FUNC
/* Shared between builtin_date.c (procedural date functions) and
 * builtin_date_parse.c (the DateTime family) */
PH7_PRIVATE sxi32 DateFormat(ph7_context *pCtx,const char *zIn,int nLen,Sytm *pTm,int uSec);
PH7_PRIVATE sxi32 DateFormatEx(ph7_context *pCtx,const char *zIn,int nLen,Sytm *pTm,int uSec,sxi64 iUShift);
PH7_PRIVATE void PH7_VmLogTimestamp(ph7_vm *pVm,SyBlob *pOut);
PH7_PRIVATE sxi64 DtDaysFromCivil(sxi64 y,int m,int d);
PH7_PRIVATE void DtCivilFromDays(sxi64 z,sxi64 *py,int *pm,int *pd);
PH7_PRIVATE sxi64 DtFloorDiv(sxi64 a,sxi64 b);
PH7_PRIVATE void DtFillSytm(sxi64 iTs,sxi32 iOff,char *zZone,Sytm *pTm);
PH7_PRIVATE void DtNowUs(ph7_vm *pVm,sxi64 *piSec,int *puSec);
/* The script default zone as the tz database sees it: an index or -1, and the
 * offset/abbreviation/is-DST that index is on at an instant. Shared with
 * builtin_date.c so the procedural doors ask the same question the DateTime
 * family does. Both answer "no database zone" harmlessly with the flag off. */
PH7_PRIVATE int DtDefaultTzIndex(ph7_vm *pVm);
PH7_PRIVATE sxi32 DtTzOffsetOf(int iTz,sxi32 iFixed,sxi64 iTs,int *pbDst,
	const char **pzAbbr,int *pnAbbr);
#ifdef PH7_ENABLE_TZDB
/* The embedded IANA database (builtin_date_tzdb.c). Absent from the tiny build
 * on purpose -- the payload is ~296 KB -- so every caller asks PH7_TzFind()
 * first and keeps its fixed-offset path for the answer -1. */
PH7_PRIVATE int PH7_TzFind(const char *zName,int nName);
PH7_PRIVATE int PH7_TzAbbrFind(const char *zName,int nName,sxi32 *piOff,int *pbDst,
	const char **pzCanon,int *pnCanon);
PH7_PRIVATE int PH7_TzAbbrCount(void);
PH7_PRIVATE const char * PH7_TzAbbrAt(int i,int *pnName,int *pnRow);
PH7_PRIVATE int PH7_TzAbbrRowAt(int i,int j,sxi32 *piOff,int *pbDst,int *piZone);
PH7_PRIVATE const char * PH7_TzAbbrZoneFind(const char *zName,int nName,sxi64 iOff,
	sxi64 iDst,int *pnZone);
PH7_PRIVATE int PH7_TzCount(void);
PH7_PRIVATE int PH7_TzAt(int i);
PH7_PRIVATE const char * PH7_TzName(int iZone,int *pnName,int *pbBackward);
PH7_PRIVATE int PH7_TzGroup(int iZone);
PH7_PRIVATE const char * PH7_TzCountry(int iZone);
PH7_PRIVATE void PH7_TzLocation(int iZone,double *prLat,double *prLong,
	const char **pzComment,int *pnComment);
PH7_PRIVATE const char * PH7_TzVersion(void);
PH7_PRIVATE int PH7_TzOffsetAt(int iZone,sxi64 iTs,sxi32 *piOff,int *pbDst,
	const char **pzAbbr,int *pnAbbr);
PH7_PRIVATE int PH7_TzTransitionAt(int iZone,sxi64 iTs,sxi64 *piTrans);
PH7_PRIVATE int PH7_TzTransCount(int iZone);
PH7_PRIVATE int PH7_TzTransAt(int iZone,int i,sxi64 *piTs,sxi32 *piOff,int *pbDst,
	const char **pzAbbr,int *pnAbbr);
PH7_PRIVATE int PH7_TzTransNextPosix(int iZone,sxi64 iTs,sxi64 *piTs,sxi32 *piOff,
	int *pbDst,const char **pzAbbr,int *pnAbbr);
PH7_PRIVATE int PH7_TzLocalToUtc(int iZone,sxi64 iLocal,sxi64 *piTs,sxi32 *piOff);
PH7_PRIVATE int PH7_TzLocalToUtcFirst(int iZone,sxi64 iLocal,sxi64 *piTs,sxi32 *piOff);
PH7_PRIVATE int PH7_TzLocalToUtcDst(int iZone,sxi64 iLocal,int bDstNow,sxi64 *piTs,sxi32 *piOff);
PH7_PRIVATE int PH7_TzLocalToUtcSeed(int iZone,sxi64 iLocal,sxi32 iOffNow,int bDstNow,
	sxi64 *piTs,sxi32 *piOff);
#endif /* PH7_ENABLE_TZDB */
/* mbstring's single-byte code pages read the way glibc's iconv(3) reads them,
 * for builtin_iconv.c (builtin_mb.c). iPage 0..19 is Windows-1254, ISO-8859-2
 * to -10, -13 to -16, Windows-1251, CP866, KOI8-R, KOI8-U, ArmSCII-8, CP850, in
 * that order, and PH7_MB_PAGE_CP1252 is Windows-1252. */
#define PH7_MB_PAGE_CP1252 20
PH7_PRIVATE sxu32 PH7_MbPageDecode(int iPage,unsigned char c);
PH7_PRIVATE int PH7_MbPageEncode(int iPage,sxu32 cp);
#ifdef PH7_ENABLE_JIS
/* The Japanese legacy character sets (builtin_jis.c). Absent from the tiny
 * build on purpose -- the table is ~31 KB -- so a framing that needs it is not
 * a known encoding there at all, rather than a known one that answers wrong. */
PH7_PRIVATE sxu32 PH7_JisX0208ToUni(int iRow,int iCell);
PH7_PRIVATE sxu32 PH7_MbKrCell(unsigned int l,unsigned int t);
PH7_PRIVATE int PH7_MbKrCellOf(sxu32 cp,unsigned char *pL,unsigned char *pT);
PH7_PRIVATE int PH7_JisX0208FromUni(sxu32 cp,int *piRow,int *piCell);
PH7_PRIVATE sxu32 PH7_JisX0212ToUni(int iRow,int iCell);
PH7_PRIVATE int PH7_JisX0212FromUni(sxu32 cp,int *piRow,int *piCell);
PH7_PRIVATE sxu32 PH7_Gb2312ToUni(int iRow,int iCell);
PH7_PRIVATE int PH7_Gb2312FromUni(sxu32 cp,int *piRow,int *piCell);
PH7_PRIVATE sxu32 PH7_Big5ToUni(int iLead,int iTrail);
PH7_PRIVATE int PH7_Big5FromUni(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE sxu32 PH7_GbkToUni(int iLead,int iTrail);
PH7_PRIVATE int PH7_GbkFromUni(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE sxu32 PH7_GbkPuaToUni(int iLead,int iTrail);
PH7_PRIVATE int PH7_GbkPuaFromUni(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE int PH7_GbkMbFold(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE sxu32 PH7_Gb18030TwoToUni(int iLead,int iTrail);
PH7_PRIVATE int PH7_Gb18030TwoFromUni(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE sxu32 PH7_Gb18030FourToUni(sxu32 i);
PH7_PRIVATE sxi32 PH7_Gb18030UniToFour(sxu32 cp);
PH7_PRIVATE int PH7_Gb18030Encode(sxu32 cp,unsigned char *zOut);
PH7_PRIVATE sxu32 PH7_Cp932ExtToUni(int iLead,int iTrail);
PH7_PRIVATE int PH7_Cp932ExtFromUni(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE sxu32 PH7_Cp932OverToUni(int iLead,int iTrail);
PH7_PRIVATE int PH7_Cp932FixFromUni(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE int PH7_NecRow13FromUni(sxu32 cp,int *piCol);
PH7_PRIVATE sxu32 PH7_Cp932Cell(int l,int t);
PH7_PRIVATE int PH7_Cp932Encode(sxu32 cp,unsigned char *zOut);
PH7_PRIVATE sxu32 PH7_Cp51932Cell(int l,int t);
PH7_PRIVATE int PH7_Cp51932NecIbmFromUni(sxu32 cp,int *piLead,int *piTrail);
PH7_PRIVATE sxu32 PH7_EucJpMsCell2(int l,int t);
PH7_PRIVATE sxu32 PH7_EucJpMsCell3(int t,int b);
PH7_PRIVATE int PH7_EucJpMsEncode(sxu32 cp,unsigned char *zOut);
PH7_PRIVATE sxu32 PH7_EucJpMsIbmToUni(int k);
PH7_PRIVATE int PH7_EucJpMsIbmFromUni(sxu32 cp);
PH7_PRIVATE sxu32 PH7_JisX0201RomanToUni(int c);
PH7_PRIVATE int PH7_JisX0201RomanFromUni(sxu32 cp,int *piByte);
PH7_PRIVATE sxu32 PH7_JisX0201KanaToUni(int c);
PH7_PRIVATE int PH7_JisX0201KanaFromUni(sxu32 cp,int *piByte);
#endif /* PH7_ENABLE_JIS */
#endif /* PH7_DISABLE_BUILTIN_FUNC */
PH7_PRIVATE const char * PH7_VmBuiltinSigLookup(const char *zName,sxu32 nLen,const char **pzRet);
PH7_PRIVATE void PH7_VmStoreArgByRef(ph7_vm *pVm,ph7_value *pArg,ph7_value *pNewVal);
PH7_PRIVATE int PH7_VmArrayInitArgByRef(ph7_context *pCtx,ph7_value *pArg);
PH7_PRIVATE sxi32 PH7_ValueToStringUV(ph7_context *pCtx,ph7_value *pValue,const char **pzData,int *pnLen);
PH7_PRIVATE void PH7_ValueToStringUVOnce(ph7_context *pCtx,ph7_value *pValue,const char **pzData,int *pnLen);
PH7_PRIVATE ph7_class *PH7_ValueToStringUVDefer(ph7_context *pCtx,ph7_value *pValue,const char **pzData,int *pnLen);
PH7_PRIVATE void PH7_VmThrowWarningFmt(ph7_vm *pVm,const char *zFmt,...);
PH7_PRIVATE sxi32 PH7_CheckCallbackArg(ph7_context *pCtx,ph7_value *pCb,int iArg,const char *zParam,int bNullable);
PH7_PRIVATE sxi32 PH7_CheckCallbackReason(ph7_context *pCtx,ph7_value *pCb,int iArg,const char *zParam,int bNullable);
PH7_PRIVATE sxi32 PH7_VmInstallReflection(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInstallReflectionTypes(ph7_vm *pVm); /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_VmInstallReflectionSmall(ph7_vm *pVm); /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_VmInstallReflectionAttribute(ph7_vm *pVm); /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_VmInstallReflectionEnum(ph7_vm *pVm); /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_VmInstallReflectionClass(ph7_vm *pVm); /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_VmInstallReflectionFunc(ph7_vm *pVm);  /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_VmInstallReflectionHookType(ph7_vm *pVm); /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_VmInstallReflectionMember(ph7_vm *pVm); /* vm_builtin_reflection.c */
PH7_PRIVATE sxi32 PH7_ClosurePresent(ph7_vm *pVm,ph7_class_instance *pThis,
	ph7_value *pOut,int bDebug); /* vm_builtin_reflection.c: Closure's ph7_class::xPresent */
PH7_PRIVATE sxi32 PH7_VmInstallBuiltinLib(ph7_vm *pVm); /* vm_builtin_lib.c */
PH7_PRIVATE ph7_class_instance * PH7_VmNewClosure(ph7_vm *pVm,const SyString *pName,
	ph7_class_instance *pBoundThis,const SyString *pScope);
PH7_PRIVATE sxi32 PH7_VmEnforcePropStore(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue);
PH7_PRIVATE int PH7_VmSlotRefCount(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxi32 PH7_VmInit(ph7_vm *pVm,ph7 *pEngine);
PH7_PRIVATE sxi32 PH7_VmConfigure(ph7_vm *pVm,sxi32 nOp,va_list ap);
PH7_PRIVATE sxi32 PH7_VmByteCodeExec(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmFramelessArity(const SyString *pName,int nArgs);
/* Fiber API helpers (used by api.c) */
PH7_PRIVATE int PH7_VmIsFiber(ph7_vm *pVm, ph7_value *pVal);
PH7_PRIVATE sxi32 PH7_VmFiberStart(ph7_vm *pVm, ph7_value *pFiber, int nArg, ph7_value **apArg, ph7_value *pResult);
PH7_PRIVATE sxi32 PH7_VmFiberResume(ph7_vm *pVm, ph7_value *pFiber, ph7_value *pSendValue, ph7_value *pResult);
PH7_PRIVATE int PH7_VmFiberIsSuspended(ph7_vm *pVm, ph7_value *pFiber);
PH7_PRIVATE int PH7_VmFiberIsTerminated(ph7_vm *pVm, ph7_value *pFiber);
PH7_PRIVATE ph7_value * PH7_VmFiberReturnValue(ph7_vm *pVm, ph7_value *pFiber);
PH7_PRIVATE sxi32 PH7_VmRelease(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmReset(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmMakeReady(ph7_vm *pVm);
PH7_PRIVATE sxu32 PH7_VmInstrLength(ph7_vm *pVm);
PH7_PRIVATE VmInstr * PH7_VmPopInstr(ph7_vm *pVm);
PH7_PRIVATE VmInstr * PH7_VmPeekInstr(ph7_vm *pVm);
PH7_PRIVATE VmInstr * PH7_VmPeekNextInstr(ph7_vm *pVm);
PH7_PRIVATE VmInstr *PH7_VmGetInstr(ph7_vm *pVm,sxu32 nIndex);
PH7_PRIVATE SySet * PH7_VmGetByteCodeContainer(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmAnonTplDeclared(ph7_vm *pVm,ph7_vm_func *pFunc);
PH7_PRIVATE void PH7_VmAnonTplUnitEnd(ph7_vm *pVm,void *pChunk,sxu32 nSerial);
PH7_PRIVATE void PH7_VmAnonTplRehome(ph7_vm *pVm,sxu32 nMark,void *pFrom,void *pTo);
PH7_PRIVATE sxi32 PH7_VmSetByteCodeContainer(ph7_vm *pVm,SySet *pContainer);
PH7_PRIVATE sxi32 PH7_VmEmitInstr(ph7_vm *pVm,sxi32 iOp,sxi32 iP1,sxu32 iP2,void *p3,sxu32 *pIndex);
PH7_PRIVATE sxu32 PH7_VmRandomNum(ph7_vm *pVm);
/* The wall clock as php reads it: epoch seconds and the sub-second microseconds,
 * through whatever source this build/embedder has (see DateNow). uniqid() is the
 * second caller after the date surface itself. */
PH7_PRIVATE void PH7_VmClockNow(ph7_vm *pVm,ph7_int64 *pSec,ph7_int64 *pUsec);
/* php's `php_combined_lcg()`: a double in [0,1) from the two L'Ecuyer streams on
 * the VM. Seeds them on first use. */
PH7_PRIVATE double PH7_VmCombinedLcg(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmMtSrand(ph7_vm *pVm,sxu32 nSeed,int bLegacyTwist);
PH7_PRIVATE sxu32 PH7_VmMtRand(ph7_vm *pVm);
PH7_PRIVATE sxi64 PH7_VmMtRandRange(ph7_vm *pVm,sxi64 iMin,sxi64 iMax);
PH7_PRIVATE void PH7_VmReleaseInstanceAttr(ph7_vm *pVm,VmClassAttr *pVmAttr);
PH7_PRIVATE sxi32 PH7_VmCallClassMethod(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_method *pMethod,
	ph7_value *pResult,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_VmCallClassMethodMap(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_method *pMethod,
	ph7_value *pResult,int nArg,ph7_value **apArg,VmCallArgMap *pMap);
PH7_PRIVATE sxi32 PH7_VmCallIteratorMethod(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_method *pMethod,
	ph7_value *pResult);
PH7_PRIVATE sxi32 PH7_VmCallMethodSwallow(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_method *pMethod,
	ph7_value *pResult,int nArg,ph7_value **apArg,int *pbThrew);
PH7_PRIVATE sxi32 PH7_VmCallMethodUnchecked(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_method *pMethod,
	ph7_value *pResult,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_VmCallUserFunction(ph7_vm *pVm,ph7_value *pFunc,int nArg,ph7_value **apArg,ph7_value *pResult);
PH7_PRIVATE sxi32 PH7_VmCallUserFunctionWithMap(ph7_vm *pVm,ph7_value *pFunc,int nArg,ph7_value **apArg,ph7_value *pResult,VmCallArgMap *pArgMap);
PH7_PRIVATE ph7_class_instance * PH7_VmCallerThisFor(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE ph7_class_instance * PH7_VmCallerThis(ph7_vm *pVm);
PH7_PRIVATE ph7_class_instance * PH7_VmFrameThis(ph7_vm *pVm,VmFrame *pFrame);
PH7_PRIVATE ph7_class * PH7_VmClosureFuncScope(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pBound,
	int bThis,ph7_class *pFrom);
PH7_PRIVATE ph7_class_instance * PH7_VmStaticFallbackThis(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE sxi32 PH7_VmDispatchMagicCall(ph7_vm *pVm,ph7_class *pClass,ph7_class *pLsb,
	ph7_class_instance *pThis,
	const char *zName,sxu32 nName,ph7_value *pResult,int nArg,ph7_value **apArg,VmCallArgMap *pArgMap);
/* Per-element callback for PH7_VmIteratorWalk: return SXRET_OK to continue,
 * SXERR_EOF to stop early (not an error), or PH7_EXCEPTION/PH7_ABORT to propagate. */
typedef sxi32 (*ProcIterStep)(ph7_vm *pVm,ph7_value *pKey,ph7_value *pValue,void *pUserData);
PH7_PRIVATE sxi32 PH7_VmIteratorWalk(ph7_vm *pVm,ph7_value *pObj,ProcIterStep xStep,void *pUserData);
PH7_PRIVATE sxi32 PH7_VmCallUserFunctionAp(ph7_vm *pVm,ph7_value *pFunc,ph7_value *pResult,...);
PH7_PRIVATE sxi32 PH7_VmUnsetMemObj(ph7_vm *pVm,sxu32 nObjIdx,int bForce);
PH7_PRIVATE void PH7_VmWarnByRefArgsGivenValue(ph7_vm *pVm,ph7_value *pCallable,int nArg,ph7_hashmap_node **apNode,SyString *aNames);
PH7_PRIVATE sxi32 PH7_VmByRefArgsGivenValue(ph7_vm *pVm,ph7_class *pOwner,ph7_vm_func *pFunc,ph7_value *pCallable,int nArg,ph7_value **apArg,ph7_hashmap_node **apNode,SyString *aNames);
PH7_PRIVATE sxi32 PH7_VmCufDropByRefArgs(ph7_context *pCtx,ph7_value *pCallable,int nArg,ph7_value **apArg,
	SyString *aNames);
PH7_PRIVATE void PH7_VmRandomString(ph7_vm *pVm,char *zBuf,int nLen);
PH7_PRIVATE ph7_class * PH7_VmPeekTopClass(ph7_vm *pVm);
PH7_PRIVATE ph7_class * PH7_VmPeekSelfClass(ph7_vm *pVm);
PH7_PRIVATE ph7_class * PH7_VmTraitUsingClass(ph7_vm *pVm,ph7_class *pTrait,ph7_class *pFrom);
PH7_PRIVATE ph7_class * PH7_VmMemberOwnerClass(ph7_class *pDeclClass,ph7_class *pFrom);
PH7_PRIVATE int PH7_VmEvalConstExpr(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut);
PH7_PRIVATE void PH7_ClassRenderDecl(ph7_vm *pVm,ph7_class *pScope,ph7_vm_func *pFunc,SyBlob *pOut);
/* One parameter of a native method's zSig, read the way Reflection reads it: every
 * SyString points into zSig (static storage), and a `~` type marker is stripped. */
typedef struct ph7_sig_param ph7_sig_param;
struct ph7_sig_param
{
	SyString sName;   /* past the '$' */
	SyString sType;   /* nByte 0: untyped */
	SyString sDef;    /* the default's source text; nByte 0: none (or `= ?`) */
	int bByRef, bVariadic, bOptional;
};
PH7_PRIVATE int PH7_NativeSigParam(const char *zSig,int iPos,ph7_sig_param *pOut);
PH7_PRIVATE void PH7_NativeSigDefaultText(ph7_vm *pVm,const SyString *pDef,SyBlob *pOut);
PH7_PRIVATE int PH7_ClassFoldDefaultCompile(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut,int bNamespaced,ph7_class *pScope);
PH7_PRIVATE int PH7_ClassFoldDefault(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_ClassCheckOverrideCompat(ph7_gen_state *pGen,ph7_class *pBase,ph7_class *pSub,
	ph7_class_method *pParent,ph7_class_method *pChild,int bCtorExempt);
/* PH7_ClassCheckOverrideCompat's bCtorExempt bits beyond the constructor exemption. */
#define PH7_OVERRIDE_ANY_LEVEL 0x02 /* the parent is a trait's abstract requirement: no access-level rule */
#define PH7_OVERRIDE_CHILD_DECL 0x04 /* name the child by its declaring trait, not the composing class */
PH7_PRIVATE ph7_class * PH7_VmPeekDeclaringClass(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmIsCallable(ph7_vm *pVm,ph7_value *pValue,int CallInvoke);
PH7_PRIVATE int PH7_VmArrayCallableParts(ph7_vm *pVm,ph7_hashmap *pMap,ph7_value **ppTarget,ph7_value **ppMethod);
PH7_PRIVATE int PH7_VmCallableMethodAccessible(ph7_vm *pVm,ph7_class *pClass,ph7_class_method *pMethod);
PH7_PRIVATE int PH7_VmCallableStringParts(const char *zName,sxu32 nName,
	const char **pzCls,sxu32 *pnCls,const char **pzMeth,sxu32 *pnMeth);
PH7_PRIVATE int PH7_VmQualifiedCallableMethod(ph7_vm *pVm,ph7_class *pOrg,const char *zName,sxu32 nName,
	ph7_class **ppClass,const char **pzCls,sxu32 *pnCls,const char **pzMeth,sxu32 *pnMeth,
	char *zBuf,int nBuf,const char **pzWhy);
PH7_PRIVATE int PH7_VmClassLookupRaised(ph7_vm *pVm,sxi32 nBrcBefore,const void *pResumeBefore);
PH7_PRIVATE const char * PH7_VmCallableReason(ph7_vm *pVm,ph7_value *pValue,char *zBuf,int nBuf);
PH7_PRIVATE sxi32 PH7_VmCallableDeprecation(ph7_vm *pVm,ph7_value *pValue);
PH7_PRIVATE sxi32 PH7_VmCallableDeprecationFenced(ph7_vm *pVm,ph7_value *pValue,ph7_class_instance **ppExc);
PH7_PRIVATE void PH7_VmCallableName(ph7_vm *pVm,ph7_value *pValue,SyBlob *pOut);
PH7_PRIVATE ph7_value * PH7_VmExtractSuper(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE ph7_value * PH7_VmFilterInput(ph7_vm *pVm,int iType,const char *zSuper,sxu32 nSuper);
PH7_PRIVATE sxi32 PH7_VmHashmapInsert(ph7_hashmap *pMap,const char *zKey,int nKeylen,const char *zData,int nLen);
/* The file:// strip is pure string work and the VFS layer needs it in every
 * build, disk IO enabled or not. */
PH7_PRIVATE const char * PH7_VmFileUrlLocalPath(const char *zPath);
PH7_PRIVATE int PH7_VmUrlSchemeLen(const char *zIn,int nByte);
#ifndef PH7_DISABLE_DISK_IO
PH7_PRIVATE const ph7_io_stream * PH7_VmGetStreamDevice(ph7_vm *pVm,const char **pzDevice,int nByte);
PH7_PRIVATE int PH7_VmStreamDeviceSuppressed(ph7_vm *pVm,const ph7_io_stream *pStream);
PH7_PRIVATE ph7_io_stream * PH7_VmFindStreamDevice(ph7_vm *pVm,const char *zName,int nName);
PH7_PRIVATE int PH7_VmStreamSchemeDisabled(ph7_vm *pVm,const char *zName,int nName);
PH7_PRIVATE int PH7_VmStreamDeviceIsRemoteHost(const char *zUri,int nByte,int *pnScheme);
#endif /* PH7_DISABLE_BUILTIN_FUNC || PH7_DISABLE_DISK_IO */
/* vm_http.c function prototypes */
PH7_PRIVATE sxi32 PH7_VmHttpSplitURI(SyhttpUri *pOut,const char *zUri,sxu32 nLen);
PH7_PRIVATE sxi32 PH7_VmHttpProcessRequest(ph7_vm *pVm,const char *zRequest,int nByte);
/* vm_http_response.c function prototypes */
PH7_PRIVATE void PH7_RegisterHttpResponseFunctions(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmReleaseResponseHeaders(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmHttpDate(sxi64 iWhen,char *zBuf,int nBuf);
PH7_PRIVATE void PH7_VmSetResponseHeader(ph7_vm *pVm,const char *zName,const char *zValue,sxu32 nValue);
PH7_PRIVATE void PH7_VmUpdateResponseCode(ph7_vm *pVm,int iCode);
PH7_PRIVATE void PH7_VmSetStatusLine(ph7_vm *pVm,const char *zLine,sxu32 nLine);
PH7_PRIVATE void PH7_VmDefaultContentType(ph7_vm *pVm,SyBlob *pOut);
PH7_PRIVATE int PH7_VmHeaderLine(ph7_context *pCtx,const char *zHeader,int nLen,int bReplace,int iCode);
PH7_PRIVATE int PH7_VmObInHandler(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmResponseHeaderLine(const VmResponseHeader *pHdr,SyBlob *pOut);
PH7_PRIVATE void PH7_VmRemoveCookieByName(ph7_vm *pVm,const char *zName,sxu32 nName);
PH7_PRIVATE void PH7_VmEmitCookie(ph7_vm *pVm,const char *zName,sxu32 nName,
	const char *zValue,sxu32 nValue,int bEncode,sxi64 iExpires,
	const char *zPath,sxu32 nPath,const char *zDomain,sxu32 nDomain,
	int bSecure,int bHttpOnly,const char *zSame,sxu32 nSame,int bPartitioned);
/* vm_pcre.c function prototypes */
#ifdef PH7_ENABLE_PCRE
PH7_PRIVATE void PH7_RegisterPcreFunctions(ph7_vm *pVm);
PH7_PRIVATE int PH7_MbEncodingLookup(const char *z,int n);
PH7_PRIVATE const char * PH7_MbEncodingCanonical(int iNameId);
PH7_PRIVATE int PH7_MbEncodingIsUtf8(int iNameId);
PH7_PRIVATE int PH7_MbBufferValid(const char *z,sxu32 n,int iNameId);
PH7_PRIVATE sxu32 PH7_MbDecodeAt(const char *z,sxu32 n,int iNameId,sxu32 *pLen);
PH7_PRIVATE void PH7_RegisterPcreConstants(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_PcreMatchQuiet(ph7_context *pCtx,const char *zPat,int nPat,
	const char *zSub,int nSub,int *pMatched);
PH7_PRIVATE int PH7_PcrePatternCheck(ph7_vm *pVm,const char *zPattern,int nLen,
	char *zErr,sxu32 nErr);
/* RegexIterator's five operation modes, php's REGIT_MODE_* values — they are the
 * class constants, so the numbers are php-visible and fixed. */
#define PH7_REGIT_MATCH        0
#define PH7_REGIT_GET_MATCH    1
#define PH7_REGIT_ALL_MATCHES  2
#define PH7_REGIT_SPLIT        3
#define PH7_REGIT_REPLACE      4
PH7_PRIVATE sxi32 PH7_PcreRegitApply(ph7_context *pCtx,int iMode,ph7_value *pPattern,
	ph7_value *pSubject,int iPregFlags,ph7_value *pRepl,ph7_value *pOut,int *pbOk);
#endif /* PH7_ENABLE_PCRE */
/* One resource pointer's php-visible id. Allocated per distinct resource and
 * owned by ph7_vm.hResourceId, whose key is the `pRes` field itself (SyHash
 * stores the key POINTER, so it must outlive the entry). Core (used by
 * PH7_VmResourceId) — must NOT sit under PH7_ENABLE_LIBXML or the tiny build,
 * which omits libxml, fails to compile it. */
typedef struct phl_res_id phl_res_id;
struct phl_res_id {
	void *pRes;   /* The resource pointer, and the hash key */
	sxu32 nId;    /* php-visible id */
};
/* The first id a script's own resource takes: 1..3 are STDIN, STDOUT, STDERR. */
#define PH7_RES_ID_FIRST 4
#ifdef PH7_ENABLE_LIBXML
/* One entry in the per-VM libxml error queue (mirrors php's LibXMLError:
 * level/code/column/message/file/line).  Strings are SyMemBackend copies
 * owned by the queue and released by PH7_LibxmlClearErrors(). */
typedef struct phl_libxml_err phl_libxml_err;
struct phl_libxml_err {
	int iLevel;      /* LIBXML_ERR_WARNING/ERROR/FATAL */
	int iCode;       /* raw libxml2 error code */
	int iLine;
	int iColumn;
	SyString sMsg;   /* message text, trailing newline preserved (php parity) */
	SyString sFile;  /* source file/URI, empty for in-memory strings */
};
/* Per-VM owner of one libxml document tree.  See the lifetime notes at the
 * top of vm_libxml.c: docs are only freed at VM reset/release, never while
 * PHP code could still hold a wrapper into them. */
typedef struct phl_xmldoc phl_xmldoc;
struct phl_xmldoc {
	void *pDoc;         /* xmlDocPtr (void* keeps libxml headers out of ph7int.h) */
	SySet aOrphans;     /* xmlNodePtr's unlinked from the tree but still owned */
	/* The stand-in NODES a DTD's NOTATION declarations are answered through:
	 * an xmlNotation is {name, PublicID, SystemID} and nothing else -- it has
	 * no type field, so it cannot be walked as a node -- and php builds an
	 * entity-shaped node per lookup. One per declaration is built here and
	 * kept, so the wrapper identity every other node has holds for these too;
	 * they need their own free (vm_libxml.c), since xmlFreeNode would read
	 * an xmlEntity's length/etype pair as a node's property list. */
	SySet aNotations;   /* synthesized XML_NOTATION_NODE xmlNodePtr's */
	/* The stand-in ATTRIBUTES php 8.4's tree answers a namespace DECLARATION
	 * through: that tree lists `xmlns:p` in the attribute map as an attribute
	 * of its own, and libxml keeps a declaration in an xmlNs, which is not a
	 * node.  One stand-in is built per declaration and kept here so the
	 * wrapper identity every other node has holds for these too; each owns
	 * the xmlns-namespace handle it points at, and neither is linked into the
	 * element, so both need their own free (vm_libxml.c). */
	SySet aNsAttrs;     /* synthesized XML_ATTRIBUTE_NODE xmlAttrPtr's */
	/* A `<template>` element's CONTENT, which is not its children. php's HTML
	 * parser puts what it parsed between the tags into a DOCUMENT FRAGMENT of
	 * the template's own and leaves the element childless, and both halves of
	 * that are observable: the content is invisible to `childNodes`,
	 * `firstChild`, `hasChildNodes()` and `textContent` and VISIBLE to the two
	 * writers and to `innerHTML`, while a child a program APPENDS is the mirror
	 * image. No rule that hides or shows ONE list answers both, so the storage
	 * is the answer: the fragment lives here, keyed by the element it belongs
	 * to, never linked into the tree. Each is freed with the document
	 * (vm_libxml.c); nesting is flat, a template inside a fragment holding its
	 * own entry here. */
	SySet aTemplates;   /* phl_domtpl pairs: element -> its content fragment */
	int bQuirks;        /* An HTML document's quirks mode, as its parse left it (0 for
	                     * one built empty): php's fragment parsing reads it, and in
	                     * quirks mode a `<table>` does not close an open `<p>`. */
	ph7_vm *pVm;        /* Owning VM (error routing from libxml callbacks) */
	void *pDocObj;      /* The DOMDocument wrapper for this tree, BORROWED, or 0.
	                     * ext/dom keys its per-node wrapper cache on the document
	                     * OBJECT, so `dom_import_simplexml()` needs the one this
	                     * tree already has -- that is what makes two imports of the
	                     * same node the same DOMElement, and what makes an import
	                     * back out of a SimpleXML that came FROM a DOMDocument
	                     * answer that document's own nodes. Cleared by
	                     * DOMDocument's xRelease when the object goes, so the
	                     * pointer is never stale. */
	/* Which of the two DOM class trees this document has been imported into by
	 * ext/simplexml, and 0 while neither door has run. php latches it on the
	 * TREE, not on a node: whichever of `dom_import_simplexml()` and
	 * `Dom\\import_simplexml()` runs first decides, and the other then refuses
	 * the whole document with `must not be already imported as a ...`. A modern
	 * document object standing on the tree latches it the same way (its own
	 * producer is the only door into that family), which is why a plain
	 * `new DOMDocument` does NOT -- the 2004 tree is not a choice, it is what
	 * you get when nobody chose. */
	int iSxFamily;      /* 0 = neither, 1 = the 2004 tree, 2 = php 8.4's */
	sxu32 nModNr;       /* php's document modification number (php_libxml's cache tag):
	                     * 1 when a document object first takes the tree, carried +1
	                     * across a load, bumped by the mutating doors php bumps. While
	                     * it is at most 2 (a 2004 document: `new` + a load) or 1 (a
	                     * modern one), getElementById() trusts libxml's ID table
	                     * outright -- a detached imported element included. */
	int bModernBorn;    /* the tree was MADE by php 8.4's DOM (its first family
	                     * choice was a modern document object, not an import
	                     * door): ext/simplexml's dumps are then that DOM's
	                     * serializer, as php's per-document handlers are */
	int bPreserveWS;    /* DOMDocument->preserveWhiteSpace */
	int bFormatOutput;  /* DOMDocument->formatOutput */
	sxu32 nHold;        /* Node handles (phl_domnode) naming this tree: every DOM wrapper's,
	                     * the document object's, every SimpleXML element's. The last one
	                     * given back frees the tree and this entry (PH7_LibxmlShellDrop),
	                     * as php frees a document with its last node reference. */
	phl_xmldoc *pNext;  /* Registry chain (pVm->pXmlDocs) */
};
/* One `<template>` element and the fragment holding what was parsed inside it.
 * Both are xmlNodePtr; the fragment is never linked into the tree. */
typedef struct phl_domtpl phl_domtpl;
struct phl_domtpl {
	void *pTpl;         /* the XML_ELEMENT_NODE named `template` */
	void *pFrag;        /* its XML_DOCUMENT_FRAG_NODE, owned */
};
/* One PHP-visible DOM node handle: the MEMOBJ_RES payload behind every DOM
 * wrapper object.  pNode points into pShell's tree (or IS the xmlDoc); the
 * shell outlives every handle (docs are only freed at VM reset/release). */
typedef struct phl_domnode phl_domnode;
struct phl_domnode {
	phl_xmldoc *pShell; /* Owning document registry entry */
	void *pNode;        /* xmlNodePtr / xmlDocPtr / xmlAttrPtr */
};
/* vm_libxml.c */
PH7_PRIVATE void PH7_RegisterLibxmlConstants(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInstallLibxml(ph7_vm *pVm);
PH7_PRIVATE void PH7_LibxmlVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_LibxmlVmRelease(ph7_vm *pVm);
PH7_PRIVATE void PH7_LibxmlClearErrors(ph7_vm *pVm);
PH7_PRIVATE phl_xmldoc * PH7_LibxmlNewDoc(ph7_vm *pVm,void *pXmlDocPtr);
PH7_PRIVATE int PH7_LibxmlShellLive(ph7_vm *pVm,const phl_xmldoc *pShell);
PH7_PRIVATE void PH7_LibxmlShellHold(phl_xmldoc *pShell);
PH7_PRIVATE void PH7_LibxmlShellDrop(ph7_vm *pVm,phl_xmldoc *pShell);
PH7_PRIVATE sxu32 PH7_LibxmlCaptureBegin(ph7_vm *pVm);
PH7_PRIVATE sxu32 PH7_LibxmlCaptureBeginRaw(ph7_vm *pVm);
/* libxml's printf-style (generic) channel into the VM's queue; userdata is the
 * ph7_vm. Also what a validation context takes as its error/warning callback. */
PH7_PRIVATE void PH7_LibxmlGenericErr(void *pUserData,const char *zFmt,...);
PH7_PRIVATE void PH7_LibxmlCaptureEnd(ph7_vm *pVm,sxu32 nMark,const char *zFnName);
PH7_PRIVATE void PH7_LibxmlDropErrors(ph7_vm *pVm,sxu32 nMark);
/* Push one error onto the per-VM queue + last-error slot (strings copied).
 * The shared structured-error callback and the DOM schema error hooks both
 * funnel through this so ph7int.h needs no libxml types. */
PH7_PRIVATE void PH7_LibxmlCaptureEndOpts(ph7_vm *pVm,sxu32 nMark,const char *zFnName,int iOpts);
PH7_PRIVATE void PH7_LibxmlRaiseGeneric(ph7_vm *pVm,const char *zFnName,const char *zMsg);
PH7_PRIVATE void PH7_LibxmlQueueError(ph7_vm *pVm,int iLevel,int iCode,int iLine,int iColumn,
	const char *zMsg,const char *zFile);
/* vm_dom.c */
PH7_PRIVATE sxi32 PH7_VmInstallDom(ph7_vm *pVm);
/* Read a document's bytes for a loader, through php's own stream layer, with
 * libxml's `failed to load external entity` warning already raised for a file
 * that is not there. ext/simplexml's two file doors want what DOMDocument::load()
 * wants, except the NAME: bVerbatim keeps the path as written (simplexml's
 * libxml knows its file by it) where load() resolves it. */
PH7_PRIVATE int PH7_DomReadFile(ph7_context *pCtx,const char *zFile,int nFile,const char *zFn,
	SyBlob *pBody,SyBlob *pPath,int bVerbatim);
/* The document-cached wrapper for one node of pShell's tree, creating the
 * document object if this tree has none yet. ext/simplexml's two import doors
 * are the only callers: every other wrap already has a document object in hand.
 *
 * bModern is the DOOR's family, and it decides only what is MINTED -- the class
 * of a node this tree has not wrapped before, and the class of the document
 * object when there is none. A node the cache already holds comes back as it
 * was, so `Dom\\import_simplexml()` over a DOMDocument's tree answers a
 * `Dom\\Element` for a fresh node and that document's own DOMElement for one it
 * has already handed out. */
PH7_PRIVATE ph7_class_instance * PH7_DomWrapForeign(ph7_vm *pVm,phl_xmldoc *pShell,void *pNode,
	int bModern);
/* php 8.4's own serializer over a tree (pNode 0: the whole document, as
 * saveXml() writes it): what ext/simplexml's dump handlers are for a document
 * that family owns. The bytes are xmlMalloc'd into *pzOut; answers their length
 * or -1. */
PH7_PRIVATE int PH7_DomModernSave(void *pDoc,void *pNode,unsigned char **pzOut);
/* Stand php 8.4's minted bindings aside for one libxml dump of pTop, and put
 * them back: the handle the first answers is what the second takes. */
PH7_PRIVATE void * PH7_DomNsHideMinted(void *pTop);
PH7_PRIVATE void PH7_DomNsShowMinted(void *pHandle);
/* An element's attributes as the modern tree lists them (pShell a modern-born
 * document): its spelt xmlns declarations are attributes there, merged in the
 * attribute map's order -- the first, then the one after pAttr. Any other
 * document walks libxml's properties chain. What ext/simplexml READS through. */
PH7_PRIVATE void * PH7_DomAttrWalkFirst(phl_xmldoc *pShell,void *pElem);
PH7_PRIVATE void * PH7_DomAttrWalkNext(phl_xmldoc *pShell,void *pAttr);
PH7_PRIVATE int PH7_DomDeclAttrRemove(phl_xmldoc *pShell,void *pAttr);
/* XPath over a modern tree: its declarations spliced in as the attributes php's
 * tree has, for one evaluation, and put back (pRec: xmlNodePtr elements). */
PH7_PRIVATE void PH7_DomDeclSpliceOpen(phl_xmldoc *pShell,void *pAt,SySet *pRec);
PH7_PRIVATE void PH7_DomDeclSpliceClose(phl_xmldoc *pShell,SySet *pRec);
/* lexbor_num.c: lexbor's own number conversions (the CSS selector engine's) */
PH7_PRIVATE double PH7_LexborStrtod(const unsigned char *zDigits,size_t nLen,int exp);
PH7_PRIVATE size_t PH7_LexborDtoa(double value,char *z,size_t n);
/* vm_simplexml.c */
PH7_PRIVATE sxi32 PH7_VmInstallSimpleXml(ph7_vm *pVm);
PH7_PRIVATE int PH7_SxeCursorEmpty(ph7_class_instance *pObj); /* vm_simplexml.c: RII's internal-iterator read */
/* vm_xmlwriter.c */
PH7_PRIVATE sxi32 PH7_VmInstallXmlWriter(ph7_vm *pVm);
PH7_PRIVATE void PH7_XmlWriterVmSweep(ph7_vm *pVm);
/* vm_xml.c (php's ext/xml: the expat-style push-parser surface over libxml2) */
PH7_PRIVATE sxi32 PH7_VmInstallXml(ph7_vm *pVm);
PH7_PRIVATE void PH7_XmlParserVmSweep(ph7_vm *pVm);
#endif /* PH7_ENABLE_LIBXML */
#ifdef PH7_ENABLE_SQLITE
/* vm_pdo.c (ext/pdo: the driver-independent class library) */
PH7_PRIVATE sxi32 PH7_VmInstallPdo(ph7_vm *pVm);
PH7_PRIVATE void PH7_PdoVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_PdoVmRelease(ph7_vm *pVm);
/* vm_pdo_sqlite.c (ext/pdo_sqlite: the driver and its Pdo\Sqlite subclass) */
PH7_PRIVATE sxi32 PH7_VmInstallPdoSqlite(ph7_vm *pVm);
/* vm_sqlite3.c (ext/sqlite3: php's other sqlite surface, the SQLite3 class family) */
PH7_PRIVATE sxi32 PH7_VmInstallSqlite3(ph7_vm *pVm);
PH7_PRIVATE void PH7_RegisterSqlite3Constants(ph7_vm *pVm);
PH7_PRIVATE void PH7_Sqlite3VmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_Sqlite3VmRelease(ph7_vm *pVm);
#endif /* PH7_ENABLE_SQLITE */
#ifdef PH7_ENABLE_CURL
/* vm_curl.c (ext/curl: php's libcurl binding) */
PH7_PRIVATE sxi32 PH7_VmInstallCurl(ph7_vm *pVm);
PH7_PRIVATE void PH7_RegisterCurlConstants(ph7_vm *pVm);
PH7_PRIVATE void PH7_CurlVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_CurlVmRelease(ph7_vm *pVm);
#endif /* PH7_ENABLE_CURL */
/* net.c types and function prototypes */
#ifdef PH7_ENABLE_NET
#ifdef __WINNT__
#include <winsock2.h>
typedef SOCKET ph7_socket;
typedef int ph7_socklen;
#define PH7_NET_INVALID_SOCKET INVALID_SOCKET
#else
typedef int ph7_socket;
typedef unsigned int ph7_socklen;
#define PH7_NET_INVALID_SOCKET (-1)
#endif
struct sockaddr; /* Forward declaration */
/* The one failure whose MESSAGE only the caller can word: php answers
 * `php_network_getaddresses: getaddrinfo for <host> failed: ...` with the host
 * in it, reports no OS code beside it, and raises it TWICE — once from the
 * transport and once from the opener that asked. */
#define PH7_NET_ERR_RESOLVE (-3)
PH7_PRIVATE int PH7_NetInit(void);
PH7_PRIVATE int PH7_NetEnsureInit(void);
PH7_PRIVATE void PH7_NetCleanup(void);
PH7_PRIVATE ph7_socket PH7_NetListen(const char *zHost,int iPort,int iBacklog);
/*
 * The `socket` context options net.c can apply, php's own option names. A NULL
 * pointer means "none of them", which is what every internal opener passes.
 * so_broadcast and ipv6_v6only describe a datagram socket and an address family
 * this build has not got (recorded), so they are stored on the context
 * and never reach a socket.
 */
typedef struct ph7_sockopts ph7_sockopts;
struct ph7_sockopts
{
	const char *zBindHost; /* `bindto`'s host half, already parsed (0 = no bind) */
	int iBindPort;         /* `bindto`'s port half */
	int bReusePort;        /* `so_reuseport` */
	int bNoDelay;          /* `tcp_nodelay` */
	int bBroadcast;        /* `so_broadcast`: what a DATAGRAM socket needs before
	                        * it may address 255.255.255.255 at all */
	int bV6Only;           /* `ipv6_v6only`, applied to an AF_INET6 listener */
	int iBacklog;          /* `backlog`; <= 0 keeps the transport's default */
	/* OUT: how the local bind failed on the socket that was USED, which php
	 * warns about in two different wordings and never treats as fatal. */
	int iBindErr;          /* PH7_SOCKOPT_BIND_* (0 = it worked, or none asked) */
	int iBindErrno;        /* the OS code behind PH7_SOCKOPT_BIND_REFUSED */
};
#define PH7_SOCKOPT_BIND_RESOLVE 1 /* not a numeric address (php never resolves one) */
#define PH7_SOCKOPT_BIND_REFUSED 2 /* bind() itself said no */
PH7_PRIVATE ph7_socket PH7_NetBind(const char *zHost,int iPort,int bDgram,int bListen,
	int iBacklog,const ph7_sockopts *pOpt,int *pErrno,const char **pzErr);
PH7_PRIVATE ph7_socket PH7_NetConnect(const char *zHost,int iPort,int iTimeoutMs,
	int bDgram,int bAsync,ph7_sockopts *pOpt,int *pErrno,const char **pzErr);
PH7_PRIVATE ph7_socket PH7_NetAccept(ph7_socket listenSock,struct sockaddr *pAddr,ph7_socklen *pAddrLen);
PH7_PRIVATE ph7_socket PH7_NetAcceptTimed(ph7_socket listenSock,int iTimeoutMs,int *pbTimedOut,
	char *zPeer,int nPeer);
PH7_PRIVATE int PH7_NetSockName(ph7_socket sock,int bPeer,char *zBuf,int nBuf);
PH7_PRIVATE int PH7_NetHostName(char *zBuf,int nBuf,int *pErrno);
PH7_PRIVATE int PH7_NetWait(ph7_socket sock,int bWrite,int iTimeoutMs);
/* The platform-numbered socket constants, asked for by id because their VALUES
 * differ per OS (AF_INET6 is 10, 23 and 30 on three of them). */
#define PH7_NETC_PF_INET        1
#define PH7_NETC_PF_INET6       2
#define PH7_NETC_PF_UNIX        3
#define PH7_NETC_SOCK_STREAM    4
#define PH7_NETC_SOCK_DGRAM     5
#define PH7_NETC_SOCK_RAW       6
#define PH7_NETC_SOCK_SEQPACKET 7
#define PH7_NETC_SOCK_RDM       8
#define PH7_NETC_IPPROTO_IP     9
#define PH7_NETC_IPPROTO_TCP   10
#define PH7_NETC_IPPROTO_UDP   11
#define PH7_NETC_IPPROTO_ICMP  12
#define PH7_NETC_IPPROTO_RAW   13
PH7_PRIVATE ph7_int64 PH7_NetSocketConst(int iWhich);
PH7_PRIVATE int PH7_NetShutdown(ph7_socket sock,int iHow);
PH7_PRIVATE int PH7_NetAtEnd(ph7_socket sock);
PH7_PRIVATE int PH7_NetIsAlive(ph7_socket sock);
PH7_PRIVATE int PH7_NetRecvFrom(ph7_socket sock,void *pBuf,int nLen,int iFlags,char *zAddr,int nAddr);
PH7_PRIVATE int PH7_NetSendTo(ph7_socket sock,const void *pBuf,int nLen,int iFlags,
	const char *zHost,int iPort,int *pErrno);
PH7_PRIVATE int PH7_NetSocketPair(int iDomain,int iType,int iProtocol,ph7_socket *aOut,int *pErrno);
PH7_PRIVATE int PH7_NetLastError(void);
PH7_PRIVATE int PH7_NetWouldBlock(void);
PH7_PRIVATE const char * PH7_NetStrError(int iErr);
PH7_PRIVATE int PH7_NetRecv(ph7_socket sock,void *pBuf,int nLen,int flags);
PH7_PRIVATE int PH7_NetSend(ph7_socket sock,const void *pBuf,int nLen,int flags);
PH7_PRIVATE int PH7_NetSendAll(ph7_socket sock,const void *pBuf,int nLen);
PH7_PRIVATE void PH7_NetClose(ph7_socket sock);
PH7_PRIVATE void PH7_NetSetTimeout(ph7_socket sock,int iMilliseconds);
PH7_PRIVATE void PH7_NetSetRwTimeout(ph7_socket sock,ph7_int64 iSeconds,ph7_int64 iMicroseconds);
PH7_PRIVATE void PH7_NetSetBlocking(ph7_socket sock,int bBlocking);
PH7_PRIVATE void PH7_NetAddrToString(const struct sockaddr *pAddr,char *zBuf,int nBufLen);
PH7_PRIVATE int PH7_NetAddrPort(const struct sockaddr *pAddr);
/* ext/sockets (builtin_sockets.c): php's BSD socket API, which is the other
 * face of the descriptors net.c drives for the stream wrappers. */
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE const ph7_builtin_func * PH7_SocketsFuncTable(sxu32 *pnEntry);
PH7_PRIVATE sxi32 PH7_VmInstallSockets(ph7_vm *pVm);
PH7_PRIVATE void PH7_RegisterSocketsConstants(ph7_vm *pVm);
PH7_PRIVATE void PH7_SocketsVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_SocketsVmRelease(ph7_vm *pVm);
/* socket_strerror()'s table: the platform's own, plus php's -10000 host-lookup
 * range, which no errno occupies. */
PH7_PRIVATE const char * PH7_SocketStrError(int iErr);
#endif
/* The three doors ext/sockets uses onto the stream device stack (vfs_stream.c). */
PH7_PRIVATE int PH7_StreamSocketHandle(io_private *pDev,ph7_socket *pOut);
PH7_PRIVATE io_private * PH7_StreamWrapSocket(ph7_context *pCtx,ph7_socket sock,int bDgram,
	const char *zLabel,const char *zUri);
PH7_PRIVATE void PH7_StreamCloseExported(io_private *pDev);
#endif /* PH7_ENABLE_NET */
/* vm_json.c function prototypes */
PH7_PRIVATE int vm_builtin_json_encode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_json_last_error(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_json_last_error_msg(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_json_decode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_json_validate(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm_serialize.c function prototypes */
PH7_PRIVATE int vm_builtin_serialize(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_unserialize(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_VmUnserializeOne(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_VmUnserializeNestedOne(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,
	ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_VmUnserializeOneAt(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,
	ph7_value *pOut,sxu32 nPre,sxu32 *pnUsed);
PH7_PRIVATE void PH7_AppendShortestReal(SyBlob *pOut,double d);
PH7_PRIVATE void PH7_AppendSerialReal(ph7_vm *pVm,SyBlob *pOut,double d,int bRaw);
/* memobj.c float-shape helper (php_gcvt/smart_str_append_double semantics);
 * shared by the float->string cast and builtin.c's printf float conversions */
#ifndef PH7_OMIT_FLOATING_POINT
PH7_PRIVATE sxi32 PH7_PhpFloatShape(char *zBuf,sxi32 nLen,int bGeneric);
#endif
/* builtin.c utf8 function prototypes */
PH7_PRIVATE sxi32 VmLocalExec(ph7_vm *pVm,SySet *pByteCode,ph7_value *pResult,int bReturnPropagates);
PH7_PRIVATE int VmLocalExecThrew(ph7_vm *pVm,sxi32 rc,const void *pResumeBefore,const void *pInlineBefore);
PH7_PRIVATE int PH7_VmIsAutoGlobal(const char *zName,sxu32 nByte);
/* The engine's two NON-refusing offset rules, shared with the native ArrayAccess
 * classes: a RESOURCE key warns and is rewritten in place to its integer id, and a
 * NULL key deprecates and then folds to the "" key (the caller falls through). */
PH7_PRIVATE int PH7_VmFloatKeyLossy(ph7_vm *pVm,ph7_value *pKey);
PH7_PRIVATE void PH7_VmOffsetResourceWarn(ph7_vm *pVm,ph7_value *pKey);
PH7_PRIVATE int PH7_VmNullOffsetDeprecate(ph7_vm *pVm,ph7_value *pKey);
/* Wording modes for PH7_VmArrayKeyArg(): the RULES are the engine's subscript
 * rules in all three, only the two sentences differ. */
#define PH7_ARRAYKEY_OFFSET 0 /* the engine's own offset wording, `$a[$k]`'s */
#define PH7_ARRAYKEY_AKE    1 /* folded array_key_exists(): engine type wording, its own null clause */
#define PH7_ARRAYKEY_ZPP    2 /* any real call: php's ZPP type wording, the same null clause */
PH7_PRIVATE sxi32 PH7_VmArrayKeyArg(ph7_context *pCtx,ph7_value *pKey,int iWording);
PH7_PRIVATE sxi32 PH7_VmExecAttrArg(ph7_vm *pVm,SySet *pByteCode,ph7_class *pDeclCls,ph7_value *pResult);
PH7_PRIVATE sxi32 VmErrorFormat(ph7_vm *pVm,sxi32 iErr,const char *zFormat,...);
PH7_PRIVATE sxi32 PH7_VmFatalError(ph7_vm *pVm,const char *zFormat,...);
PH7_PRIVATE sxi32 PH7_VmEmitCompileDiagnostic(ph7_vm *pVm,sxi32 iErr,const char *zLabel,const char *zBody,sxu32 nBody,const char *zBare,sxu32 nBare,sxu32 nLine);
PH7_PRIVATE sxu32 PH7_ClassAbstractGap(ph7_vm *pVm,ph7_class *pClass,SyBlob *pMsg);
/* vm_builtin_class.c function prototypes */
PH7_PRIVATE int PH7_VmInstanceOf(ph7_class *pThis,ph7_class *pClass);
PH7_PRIVATE int PH7_SplOuterForward(ph7_vm *pVm,ph7_class_instance *pThis,SyString *pName,ph7_class_instance **ppInner,ph7_class_method **ppMeth);
PH7_PRIVATE ph7_value * PH7_VmSplForwardCallable(ph7_vm *pVm,ph7_value *pCb,ph7_value *pScratch);
PH7_PRIVATE void PH7_VmStampThrowableSite(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE int PH7_VmClassMemberAccess(ph7_vm *pVm,ph7_class *pClass,const SyString *pAttrName,sxi32 iProtection,int bLog);
PH7_PRIVATE int PH7_VmClassAttrAccess(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,int bLog);
PH7_PRIVATE ph7_class * PH7_VmCallerScope(ph7_vm *pVm);
PH7_PRIVATE ph7_class_method * PH7_VmParentPrivateMethod(ph7_vm *pVm,ph7_class *pClass,
	ph7_class_method *pMeth,const char *zName,sxu32 nName);
PH7_PRIVATE int PH7_VmScopeOwnsPrivateMethod(ph7_vm *pVm,ph7_class *pClass,ph7_class_method *pMethod);
PH7_PRIVATE ph7_class * PH7_VmMethodScopeName(ph7_vm *pVm,ph7_class *pClass,ph7_class_method *pMeth);
PH7_PRIVATE int PH7_VmFccMethodIsDirect(ph7_vm *pVm,ph7_class *pClass,const char *zName,sxu32 nName);
PH7_PRIVATE ph7_class_instance * PH7_VmFccClassReceiver(ph7_vm *pVm,ph7_class *pClass,const char *zMeth,sxu32 nMeth);
PH7_PRIVATE ph7_class * PH7_VmClosureScopeClass(ph7_vm *pVm,ph7_class_instance *pClosure);
PH7_PRIVATE int PH7_VmClosureIsStatic(ph7_vm *pVm,ph7_class_instance *pClosure);
PH7_PRIVATE ph7_class * PH7_VmComposingClass(ph7_class *pClass,ph7_class *pDecl);
PH7_PRIVATE void PH7_ClassLevelMethodOrder(ph7_vm *pVm,ph7_class *pLevel,SyHashEntry **apLvl,sxu32 nLvl,SySet *pOut);
PH7_PRIVATE void PH7_ClassMethodRegisteredName(ph7_class *pClass,const char *zName,sxu32 nByte,SyString *pOut);
PH7_PRIVATE ph7_class * PH7_VmExtractClassFromValue(ph7_vm *pVm,ph7_value *pArg);
PH7_PRIVATE int vm_builtin_get_class(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_parent_class(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_called_class(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_property_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_method_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_class_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_interface_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_trait_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_class_alias(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_declared_classes(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_declared_interfaces(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_declared_traits(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_class_methods(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_class_parents(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_class_implements(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_class_uses(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_class_vars(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_object_vars(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_mangled_object_vars(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_is_a(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_clone(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_object_id(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_object_hash(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_is_subclass_of(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_call_user_func(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_call_user_func_array(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm_builtin_ob.c function prototypes */
PH7_PRIVATE int VmObConsumer(const void *pData,unsigned int nDataLen,void *pUserData);
PH7_PRIVATE void PH7_VmObFlushAll(ph7_vm *pVm);
PH7_PRIVATE int vm_builtin_ob_clean(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_end_clean(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_get_contents(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_get_clean(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_flush(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_get_flush(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_get_status(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_get_length(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_get_level(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_start(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_flush(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_end_flush(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_implicit_flush(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ob_list_handlers(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_output_add_rewrite_var(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_output_reset_rewrite_vars(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE void PH7_VmUrlRewriterReset(ph7_vm *pVm);
/* vm_builtin_getopt.c function prototypes */
PH7_PRIVATE int vm_builtin_getopt(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm_random.c function prototypes */
/* php's ext/random object surface: the Random\Engine contract, its errors,
 * the seeded engines and the Randomizer that consumes them. */
PH7_PRIVATE sxi32 PH7_VmInstallRandom(ph7_vm *pVm);
/* builtin_math.c function prototypes */
#ifdef PH7_ENABLE_MATH_FUNC
PH7_PRIVATE int PH7_builtin_sqrt(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_acosh(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_asinh(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_atanh(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_expm1(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_log1p(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_deg2rad(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_rad2deg(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fpow(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_exp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_floor(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_cos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_acos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_cosh(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_sin(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_asin(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_sinh(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ceil(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_tan(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_atan(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_tanh(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_atan2(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_abs(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_log(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_log10(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pow(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pi(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fmod(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hypot(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_ENABLE_MATH_FUNC */
PH7_PRIVATE int PH7_builtin_round(ph7_context *pCtx,int nArg,ph7_value **apArg);
/*
 * PHP's rounding modes (mirror ext/standard/php_math_round_mode.h). Only the
 * four HALF_* integers are exposed to userland (PHP_ROUND_HALF_UP..HALF_ODD,
 * see constant.c); the CEILING/FLOOR/TOWARD_ZERO/AWAY_FROM_ZERO modes (5..8)
 * have no userland constant but are reachable by passing the raw integer to
 * round()'s 3rd argument, which PHP 8.5 still accepts, so all eight are
 * honored. `enum RoundingMode` names all eight and numbers them DIFFERENTLY --
 * PH7_RoundingModeCase() is the translation.
 */
#define PH7_ROUND_HALF_UP        1
#define PH7_ROUND_HALF_DOWN      2
#define PH7_ROUND_HALF_EVEN      3
#define PH7_ROUND_HALF_ODD       4
#define PH7_ROUND_CEILING        5
#define PH7_ROUND_FLOOR          6
#define PH7_ROUND_TOWARD_ZERO    7
#define PH7_ROUND_AWAY_FROM_ZERO 8
/* php 8.4's `enum RoundingMode`, declared beside round() -- round() and
 * bcround() are its two consumers. */
PH7_PRIVATE sxi32 PH7_VmInstallRoundingMode(ph7_vm *pVm);
PH7_PRIVATE int PH7_RoundingModeCase(ph7_value *pVal,int *pMode);
PH7_PRIVATE int PH7_builtin_intdiv(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_number_format(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_dechex(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_decoct(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_decbin(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hexdec(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bindec(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_octdec(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_srand(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_base_convert(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin_date.c function prototypes */
PH7_PRIVATE int PH7_builtin_time(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_microtime(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_time_sleep_until(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hrtime(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getrusage(ph7_context *pCtx,int nArg,ph7_value **apArg);
#ifdef PH7_ENABLE_PCRE
PH7_PRIVATE void PH7_PcreVersionInfo(char *zBuf,int nBuf,int *pMajor,int *pMinor,int *pJit);
#endif
PH7_PRIVATE int PH7_builtin_getdate(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_gettimeofday(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_date(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_gmdate(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_localtime(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_idate(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mktime(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_date_default_timezone_get(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_date_default_timezone_set(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_date_sun_info(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_date_sunrise(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_date_sunset(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin_mb.c (UTF-8-only mb_* family) */
/* Shared ZPP helper: resolve an `int`-typed parameter with php's full contract
 * (null deprecation, lossy float / float-string deprecations, TypeErrors for
 * NAN/INF/non-numeric). Builtins with int params should use it instead of a
 * bare ph7_value_to_int64(), which coerces silently. */
PH7_PRIVATE sxi32 PH7_IntArgResolve(ph7_context *pCtx,ph7_value *pArg,const char *zFunc,
	int iArgNum,const char *zParamName,const char *zTypeStr,sxi64 *pOut);
PH7_PRIVATE int PH7_ValueToIntSat(ph7_value *pVal);
PH7_PRIVATE int PH7_builtin_mb_strlen_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_substr_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_case_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_convert_case_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_strpos_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_str_split_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_encode_numericentity_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_preferred_mime_name_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_language_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_get_info_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_parse_str_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_http_input_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_http_output_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_MbReEncodingLookup(const char *zName,int nName,int *pRow);
PH7_PRIVATE void PH7_MbIniEncodingChanged(ph7_vm *pVm,const char *zFunc);
PH7_PRIVATE void PH7_MbIniStartup(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmIniStartupWarning(ph7_vm *pVm,const char *zMsg);
PH7_PRIVATE void PH7_VmIniStartupRaw(ph7_vm *pVm,const char *zMsg);
PH7_PRIVATE void PH7_VmClassMagicValue(ph7_vm *pVm,ph7_value *pVal);
PH7_PRIVATE void PH7_VmIniStartupAbort(ph7_vm *pVm,const char *zMsg);
PH7_PRIVATE int PH7_VmIniErrorLogMode(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmIniShutdownReport(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmThrowDocrefException(ph7_context *pCtx,const char *zClass,const char *zFormat,...);
PH7_PRIVATE void PH7_BrowscapStartup(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmIniIsSet(ph7_vm *pVm,const char *zName,SyBlob *pValue);
PH7_PRIVATE int PH7_MbIniStartupAccepted(ph7_vm *pVm,const char *zName,int nName,const char *zVal,int nVal);
PH7_PRIVATE int PH7_MbIniValueAccepted(ph7_vm *pVm,const char *zName,int nName,const char *zVal,int nVal,const char *zWho);
PH7_PRIVATE int PH7_MbIniDirectiveSet(ph7_vm *pVm,const char *zName,int nName,const char *zVal,int nVal,const char *zFunc);
PH7_PRIVATE int PH7_builtin_mb_decode_numericentity_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_trim_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_internal_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_substitute_character_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_scrub_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_check_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_strwidth_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_chr_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_ord_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_ucfirst_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_strstr_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_substr_count_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_str_pad_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_strcut_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_strimwidth_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_detect_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_detect_order_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_list_encodings_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_encoding_aliases_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_convert_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_convert_variables_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_decode_mimeheader_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_convert_kana_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_encode_mimeheader_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_send_mail_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mb_output_handler_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* iconv (builtin_iconv.c) */
PH7_PRIVATE int PH7_builtin_iconv_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_IconvTranslate(SyBlob *pOut,const char *zIn,int nIn,
	const char *zFrom,int nFrom,const char *zTo,int nTo);
PH7_PRIVATE int PH7_builtin_iconv_strlen_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iconv_substr_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iconv_strpos_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iconv_strrpos_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iconv_get_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iconv_mime_encode_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iconv_mime_decode_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iconv_mime_decode_headers_f(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm_builtin_spl.c */
PH7_PRIVATE sxi32 PH7_VmInstallSpl(ph7_vm *pVm);
/* vm_builtin_tokenizer.c */
PH7_PRIVATE sxi32 PH7_VmInstallTokenizer(ph7_vm *pVm);
PH7_PRIVATE void PH7_RegisterTokenizerConstants(ph7_vm *pVm);
/* vm_builtin_session.c */
PH7_PRIVATE sxi32 PH7_VmInstallSession(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmSessionAutoStart(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmSessionShutdown(ph7_vm *pVm);
/* vm_builtin_ini.c */
PH7_PRIVATE sxi32 PH7_VmInstallIni(ph7_vm *pVm);
PH7_PRIVATE sxi64 PH7_VmIniGetInt(ph7_vm *pVm,const char *zName,sxi64 iDefault);
PH7_PRIVATE int PH7_VmApplyMemoryLimit(ph7_vm *pVm,const char *zVal,sxu32 nVal);
PH7_PRIVATE void PH7_VmApplyMaxMemoryLimit(ph7_vm *pVm,const char *zVal,sxu32 nVal);
PH7_PRIVATE void PH7_VmIniGetStr(ph7_vm *pVm,const char *zName,SyBlob *pOut);
PH7_PRIVATE void PH7_VmIniRestoreAll(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmPrecisionParse(const char *zVal,sxu32 nVal,int *piPrecision);
PH7_PRIVATE int PH7_VmIniIsUnset(ph7_vm *pVm,const char *zName);
PH7_PRIVATE sxi32 VmMagicGetTypeCheck(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pValue,int bStrict);
PH7_PRIVATE sxi64 PH7_VmIniFiberStackSize(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmIniDescribe(ph7_vm *pVm,const char *zName,sxu32 nName,
	sxi32 *piAccess,SyBlob *pOut,SyBlob *pDef);
PH7_PRIVATE int PH7_VmIniGetBool(ph7_vm *pVm,const char *zName,int bDefault);
PH7_PRIVATE void PH7_VmIniStartupReport(ph7_vm *pVm);
/* PH7_VM_CONFIG_INI_REPORT's consumer (read through va_arg, so it needs a name) */
typedef int (*ProcIniReportOut)(const void *,unsigned int,void *);
PH7_PRIVATE sxi32 PH7_VmIniReport(ph7_vm *pVm,int bDiff,ProcIniReportOut xOut,void *pUser);
PH7_PRIVATE void PH7_VmDisableFunctions(ph7_vm *pVm);
#ifdef PH7_ENABLE_PCRE
PH7_PRIVATE void PH7_PcreVmRelease(ph7_vm *pVm);
#endif
PH7_PRIVATE void PH7_VmDisableInternalFunc(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE int PH7_VmIniSet(ph7_vm *pVm,const char *zName,sxu32 nName,const char *zVal,sxu32 nVal,const char *zWho);
PH7_PRIVATE int PH7_VmIniSessionLocked(ph7_vm *pVm,const char *zName,sxu32 nName,const char *zFunc);
/* vfs_win.c / vfs_unix.c exported structs */
#ifdef __WINNT__
extern const ph7_vfs sWinVfs;
extern const ph7_io_stream sWinFileStream;
/* Would php's MapViewOfFile() copy of this plain file map a view of zero
 * requested bytes? stream_copy_to_stream() answers false then. */
PH7_PRIVATE int PH7_WinFileMapsEmptyView(void *pHandle,ph7_int64 nAhead);
/* The Win32 code (0: none) and php's text for the last failed opendir(). */
PH7_PRIVATE unsigned long PH7_WinOpenDirReason(char *zBuf,int nBuf);
/* The Win32 code (0: none) and php's text for the last failed rename(). */
PH7_PRIVATE unsigned long PH7_WinRenameReason(char *zBuf,int nBuf);
#elif defined(__UNIXES__)
extern const ph7_vfs sUnixVfs;
extern const ph7_io_stream sUnixFileStream;
#endif
/* Built-in IO stream drivers: tcp:// lives in vfs_stream.c; php://, data://
 * and the pipe (popen) stream live in vfs_io_driver.c. Registration (vfs.c)
 * and the standard-stream exporters reference them across those files. */
extern const ph7_io_stream sTCP_Stream;
/* vfs_http.c -- what a script reads BACK from an http:// exchange. The store is
 * in every build: the two php 8.4 getters over it are ordinary builtins, and a
 * build with no network simply never records anything into it. */
PH7_PRIVATE void PH7_HttpPublishHeaders(ph7_vm *pVm,SyBlob *pLines);
PH7_PRIVATE ph7_value * PH7_HttpHeaderArray(ph7_vm *pVm,SyBlob *pLines);
PH7_PRIVATE void PH7_HttpFlushResponseHeaders(ph7_vm *pVm);
PH7_PRIVATE void PH7_HttpClearResponseHeaders(ph7_vm *pVm);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE void PH7_HttpInstallFuncs(ph7_vm *pVm);
#endif
#if !defined(PH7_DISABLE_DISK_IO) && defined(PH7_ENABLE_NET)
/* ... and the wrapper itself, which is where the store is filled. */
extern const ph7_io_stream sHTTP_Stream;
#ifdef PH7_ENABLE_OPENSSL
/* The same wrapper over the ssl:// transport, which is all php's https:// is:
 * a device of its own so the SCHEME a URL was opened under is known without
 * re-reading it, since only the name it was found under says so. */
extern const ph7_io_stream sHTTPS_Stream;
/* The ssl:// transport's client handshake, for a socket that is not a stream
 * handle: the http wrapper dials its own. */
struct phl_stream_ctx;
PH7_PRIVATE int PH7_SslClientHandshake(ph7_vm *pVm,ph7_socket sock,
	struct phl_stream_ctx *pCtxRes,const char *zPeerName,void **ppSsl,void **ppSslCtx,
	char *zErr,int nErr);
PH7_PRIVATE void PH7_SslDropSession(void **ppSsl,void **ppSslCtx);
#endif
PH7_PRIVATE int PH7_HttpStreamIs(const ph7_io_stream *pStream);
PH7_PRIVATE ph7_value * PH7_HttpStreamHeaderArray(ph7_vm *pVm,void *pHandle);
PH7_PRIVATE ph7_socket * PH7_HttpStreamSocket(void *pHandle);
PH7_PRIVATE sxu32 PH7_HttpStreamUnread(void *pHandle);
PH7_PRIVATE int PH7_HttpStreamAtEof(void *pHandle);
#endif /* !PH7_DISABLE_DISK_IO && PH7_ENABLE_NET */
extern const ph7_io_stream sDATA_Stream;
extern const ph7_io_stream sPHP_Stream;
#ifndef PH7_DISABLE_BUILTIN_FUNC
/* glob:// (vfs.c): a directory whose entries are a pattern's matches. It has no
 * xOpen at all, which is php's wrapper too. The three accessors are what SPL
 * asks of a directory handle that turns out to be this one: php's
 * php_stream_is(), php_glob_stream_get_path() and php_glob_stream_get_count(). */
extern const ph7_io_stream sGLOB_Stream;
PH7_PRIVATE int PH7_GlobStreamIs(const ph7_io_stream *pStream);
PH7_PRIVATE const char * PH7_GlobStreamPath(void *pHandle,int *pnLen);
PH7_PRIVATE sxi64 PH7_GlobStreamCount(void *pHandle);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
/* IO private state carried by every open stream handle (fopen/opendir/popen
 * resources and the exported std streams). Shared between vfs.c,
 * vfs_stream.c and vfs_io_driver.c. */
struct io_private
{
	/* THE FIRST WORD, and the only field a probe may read on a resource pointer
	 * it has not identified yet. `iMagic` below sits ~240 bytes in, and a
	 * resource that is not a stream can be much smaller than that -- a
	 * Generator's context is 184 bytes -- so reading the tail magic to ask "is
	 * this a stream?" reads past the end of the object. Offset zero is in bounds
	 * for every allocation there is. Written by InitIOPrivate and by nothing
	 * else, so it also says the layout below is real: the handles that are NOT
	 * streams but open with an io_private header (a context, a filter, a bucket
	 * brigade) build theirs by hand and leave this zero. */
	sxu32 iHead;
	const ph7_io_stream *pStream; /* Underlying IO device */
	void *pHandle; /* IO handle */
	/* Unbuffered IO */
	SyBlob sBuffer; /* Working buffer */
	sxu32 nOfft;    /* Current read offset */
	/* What the opener was ASKED for. php reports both back from
	 * stream_get_meta_data() and neither was retained here, so the `uri` and
	 * `mode` keys of that array simply did not exist. sUri stays EMPTY for a
	 * stream php opens without a wrapper (a popen() pipe), which is exactly
	 * when php omits the key. */
	SyBlob sUri;     /* the path/URI as the opener received it */
	char zMode[16];  /* the mode string, php's own field width */
	/* Per-handle settings the stream_set_* family writes. */
	sxu32 nChunk;    /* stream_set_chunk_size(), php's 8192 by default */
	sxu32 nRdBufLen; /* php's readbuflen and writepos for a device read through php's */
	sxu32 nRdWritePos;/* read buffer (IoPrivateBufferFill): they decide what one fill asks */
	sxu8 bNonBlock;  /* stream_set_blocking(false) took effect at the descriptor */
	sxu8 bHasTimeout;/* stream_set_timeout() armed one, so an EAGAIN read EXPIRED */
	sxu8 bTimedOut;  /* the last read expired; php's meta `timed_out`, cleared by the next */
	sxu8 bEof;       /* a read on this handle has already come back empty */
	int iLastReadErr;/* errno of the last device read that FAILED, latched for the
	                  * reader to announce (php's "Read of N bytes failed with
	                  * errno=..." notice) and cleared once it has. 0 = nothing
	                  * to report; a read that merely found EOF never sets it. */
	sxu8 bDir;       /* opendir()/dir() handle rather than a byte stream */
	sxu8 nNoClose;   /* php's PHP_STREAM_FLAG_NO_FCLOSE: a user filter's filter() is
	                  * running on this handle, so fclose() must refuse it */
	/* Where the SCRIPT is on a device that cannot say it itself -- a popen()
	 * pipe, a socket, a directory handle. php's stream layer tracks a position
	 * for EVERY stream and only asks the device when it seeks, so ftell() on a
	 * pipe answers the bytes that have gone past rather than failing; this is
	 * that counter, and it is read only when the device has no xTell. A
	 * directory handle steps it by one php_stream_dirent per entry read
	 * (PHL_DIR_RECORD), which is the number php's own ftell() reports.
	 *
	 * It is the ONLY answer ftell() gives: php never asks the device again, and
	 * on a handle opened for APPEND the two numbers part company on the first
	 * write -- the descriptor jumps to the end of the file, php's counter moves
	 * by the bytes written. bPosSeeded records that the device has been asked
	 * once, which is php's own single lseek() at open time: it is 0 for a file
	 * and -1 for a descriptor that cannot say (a proc_open() pipe), and ftell()
	 * on the latter answers false until enough bytes have gone past. */
	ph7_int64 iPos;
	sxu8 bPosSeeded; /* the device was asked where it started */
	sxu8 bPersist;   /* opened PERSISTENTLY: get_resource_type() names it apart */
	/* The VM whose end-of-run list (aShutClose) names this stream while it is
	 * open; 0 for a stream nothing at the end of the run can observe closing. */
	ph7_vm *pShutVm;
	/* tmpfile(): php deletes the file when the stream closes, which is the last
	 * holder going or the end of the script as much as an fclose(). Set, the
	 * close removes sUri through pShutVm's VFS. */
	sxu8 bUnlinkOnClose;
	/* The stream CONTEXT this handle carries (phl_stream_ctx*), owned by the VM
	 * registry. php attaches the opener's context to a TRANSPORT stream and to
	 * nothing else, and creates one on demand for a
	 * stream_context_set_option($stream,…). */
	void *pCtxRes;
	/* The two FILTER chains this handle carries (phl_stream_filter*, head first).
	 * php runs the read chain on what came off the device before the script sees
	 * it and the write chain on what the script wrote before the device does, so
	 * a filtered read cannot be served straight into the caller's buffer: a
	 * filter changes the byte COUNT. sFilt is where the chain's output waits. */
	void *pReadFilters;   /* phl_stream_filter* — read chain head, or 0 */
	void *pWriteFilters;  /* phl_stream_filter* — write chain head, or 0 */
	SyBlob sFilt;         /* filtered bytes not yet handed to a reader */
	sxu32 nFiltOfft;      /* read offset inside sFilt */
	sxu8 bFiltDone;       /* the read chain already had its CLOSING call */
	sxu8 bFiltErr;        /* a filter REFUSED: the next read answers false, once */
	ph7_int64 iFiltPos;   /* bytes the read CHAIN has delivered: php's position
	                       * for a filtered stream counts what came OUT, which
	                       * has nothing to do with the device's own offset */
	sxu32 iMagic;   /* Sanity check to avoid misuse */
	/* How many ph7_values name this handle. php's stream is refcounted and its
	 * last holder closes it: `$h = fopen(...); $h = null;` releases the
	 * descriptor there and used to leak it here, because a handle was a bare
	 * pointer nobody owned. Counted at the three value doors (Load, Store,
	 * Release) exactly the way a hashmap and an instance already are; a holder
	 * that is NOT a ph7_value -- the VM's own STDIN/STDOUT/STDERR, the
	 * persistent-socket registry, a native object's handle slot -- takes its own
	 * count so a script dropping its copy cannot close the handle underneath it.
	 * Only a live io_private (iMagic == IO_PRIVATE_MAGIC) carries one: every
	 * other resource kind shares this header's magic word and nothing else. */
	sxi32 nValRef;
	/* The VM it was made in: the struct goes back to that VM's allocator, and
	 * its resource number out of that VM's registry, when its last value does. */
	ph7_vm *pOwnerVm;
	/* A holder that is not a ph7_value keeps a raw pointer to it -- a process
	 * record's pipe, an exported socket, an XMLWriter target, the tmpfile()
	 * list -- so it is closed as always but never FREED: that holder has no
	 * count to say it is done with it. */
	sxu8 bHeld;
	/* php's bytes_consumed: the ONE filter a running filter call reports its
	 * $consumed for (the write chain's head on a write or a close flush, a
	 * read filter winding pre-buffered bytes), and where the count goes. Every
	 * other filter() call gets NULL there. */
	void *pConsumedFor;
	ph7_int64 *pConsumed;
};
#define IO_PRIVATE_MAGIC 0xFEAC14
/* io_private.iHead: "the bytes at this pointer really are an io_private". */
#define IO_PRIVATE_HEAD_MAGIC 0x10DEA5
/* proc_open()'s handle is an io_private with this magic in the same field, which
 * is what lets one probe tell the two apart — and what php names `process`. */
#define PROC_PRIVATE_MAGIC 0x9C0DE5
/* The bare-pointer holder of a stream lets go of it (clears bHeld): a closed one
 * no value names any more is freed there. */
PH7_PRIVATE void PH7_StreamUnhold(io_private *pDev);
/* A process handle's last value is gone without proc_close(): php's resource
 * destructor -- the pipes closed, the child reaped if it already exited, the
 * record freed. */
PH7_PRIVATE void PH7_ProcValueGone(void *pProc);
/* A user-facing handle (fopen/opendir/popen) that has been fclose()'d/closedir()'d/
 * pclose()'d keeps its io_private alive but stamped with this magic, so every
 * ph7_value that still references it observes a closed resource
 * (gettype()=='resource (closed)', is_resource()==false), matching php. */
#define IO_PRIVATE_CLOSED_MAGIC 0xC105ED
/* stream_context_create()'s handle carries this magic in the same field, for the
 * same reason proc_open()'s does: php makes a context a RESOURCE, and the only
 * thing a resource probe can look at here is that word. */
#define STREAM_CTX_MAGIC 0xC07E47
/* stream_wrapper_register()'s resource: php registers the wrapper as a "stream
 * factory" that lives to the end of the request, unregistered or not. An
 * io_private-shaped record, built by hand, that only names its kind. */
#define STREAM_FACTORY_MAGIC 0x5FAC70
/* Make sure we are dealing with a valid io_private instance */
#define IO_PRIVATE_INVALID(IO) ( IO == 0 || IO->iMagic != IO_PRIVATE_MAGIC )
/*
 * One php stream CONTEXT: the wrapper => option => value map a script hands an
 * opener, plus the `notification` parameter. php's is a `stream-context`
 * resource, and a PHL resource is a bare void*, so the struct opens with an
 * io_private-compatible header (proc_open()'s handle does the same) — every
 * resource probe reads that magic and stays in bounds. The VM owns the chain
 * and drops it at reset, so a reused VM does not carry one request's default
 * context into the next.
 */
/*
 * php's STREAM_NOTIFY_* -- WHICH event a context's `notification` callback is
 * being told about -- and the three severities beside them. RESOLVE, the two
 * AUTH codes and AUTH_RESULT are php's own numbers for events no wrapper here
 * raises; they are defined because a script SWITCHES on them, and a name that
 * is missing is a fatal where an unreachable one is simply never matched.
 */
#define PHL_STREAM_NOTIFY_RESOLVE       1
#define PHL_STREAM_NOTIFY_CONNECT       2
#define PHL_STREAM_NOTIFY_AUTH_REQUIRED 3
#define PHL_STREAM_NOTIFY_MIME_TYPE_IS  4
#define PHL_STREAM_NOTIFY_FILE_SIZE_IS  5
#define PHL_STREAM_NOTIFY_REDIRECTED    6
#define PHL_STREAM_NOTIFY_PROGRESS      7
#define PHL_STREAM_NOTIFY_COMPLETED     8
#define PHL_STREAM_NOTIFY_FAILURE       9
#define PHL_STREAM_NOTIFY_AUTH_RESULT   10
#define PHL_STREAM_NOTIFY_SEVERITY_INFO 0
#define PHL_STREAM_NOTIFY_SEVERITY_WARN 1
#define PHL_STREAM_NOTIFY_SEVERITY_ERR  2
typedef struct phl_stream_ctx phl_stream_ctx;
struct phl_stream_ctx
{
	io_private base;        /* io_private-compatible header (base.iMagic == STREAM_CTX_MAGIC) */
	ph7_vm *pVm;            /* owning VM */
	ph7_value *pOptions;    /* the wrapper => (option => value) map; never 0 */
	ph7_value *pNotify;     /* the `notification` param, or 0 when none was set */
	/* php's notifier carries the PROGRESS counter on the CONTEXT rather than on
	 * the stream, and never disarms it: a context reused for a second exchange
	 * reports that exchange's request write and header read under the FIRST
	 * one's running total, until the wrapper's own progress_init resets it.
	 * That is visible from a script, so it is modelled rather than approximated. */
	sxi64 iProgress;        /* bytes counted since the last init */
	sxi64 iProgressMax;     /* what the wrapper announced, or 0 for "unknown" */
	int bProgress;          /* has an init armed the counter yet? */
	int bNotifyDead;        /* the callback threw: php stops calling it */
	/* Registry chain (pVm->pStreamCtx), DOUBLY linked: a context whose last
	 * holder goes away is freed there and then, the way php's refcounted
	 * `stream-context` resource is, so unlinking one may not walk the chain.
	 * base.nValRef counts the holders -- every ph7_value naming it through the
	 * three value doors, plus one for each NON-value holder (the VM's default
	 * context, a stream that carries one in io_private.pCtxRes). */
	phl_stream_ctx *pNext;
	phl_stream_ctx *pPrev;
};
/* The context behind a ph7_value, or 0 when the value is not one. */
PH7_PRIVATE phl_stream_ctx * PH7_StreamCtxFromValue(ph7_value *pVal);
/* The per-VM DEFAULT context (stream_context_get_default), created on demand. */
PH7_PRIVATE phl_stream_ctx * PH7_StreamCtxDefault(ph7_vm *pVm);
/* One wrapper option, or 0 when the context does not carry it. */
PH7_PRIVATE ph7_value * PH7_StreamCtxOption(phl_stream_ctx *pCtxRes,const char *zWrapper,const char *zOption);
/* Drop every context this VM created (called from PH7_VmReset). */
PH7_PRIVATE void PH7_StreamCtxVmReset(ph7_vm *pVm);
/* The `$context` argument of an opener, php's rules applied (see the body). */
PH7_PRIVATE phl_stream_ctx * PH7_StreamCtxFromArg(ph7_context *pCtx,int nArg,ph7_value **apArg,
	int iArg,const char *zArgName,int bNoDefault,int *pbThrew);
/* Arm the context PH7_StreamOpenHandle's next open runs under. */
PH7_PRIVATE void PH7_StreamCtxArm(ph7_vm *pVm,phl_stream_ctx *pRes);
/* Tell the context's `notification` callback about one event. A NULL zMsg is
 * php's null third argument; nMsg < 0 means "NUL-terminated". */
PH7_PRIVATE void PH7_StreamCtxNotify(phl_stream_ctx *pCtxRes,int iCode,int iSeverity,
	const char *zMsg,int nMsg,int iMsgCode,sxi64 iBytes,sxi64 iBytesMax);
/* php's progress notifier: arm the counter at 0 with a known maximum (and say
 * so), add to it, or report the end of the transfer. */
PH7_PRIVATE void PH7_StreamCtxProgressInit(phl_stream_ctx *pCtxRes,sxi64 iMax);
PH7_PRIVATE void PH7_StreamCtxProgressAdd(phl_stream_ctx *pCtxRes,sxi64 nDelta);
PH7_PRIVATE void PH7_StreamCtxCompleted(phl_stream_ctx *pCtxRes);
/*
 * ---------------------------------------------------------------------------
 * Stream filters.
 *
 * php runs a stream's bytes through a CHAIN on the way in and another on the
 * way out. A filter is handed a BRIGADE — the buckets that came off the device,
 * or that the script wrote — and appends what it made to a second one; what it
 * ANSWERS says whether that output may go on (PASS_ON), whether it needs more
 * input before it can produce any (FEED_ME), or whether the stream is finished
 * (ERR_FATAL). The brigade rather than one string is what lets a filter split
 * or merge its input, and what a userland filter walks with
 * stream_bucket_make_writeable().
 * ---------------------------------------------------------------------------
 */
/* php's PSFS_* filter results. */
#define PHL_PSFS_ERR_FATAL 0
#define PHL_PSFS_FEED_ME   1
#define PHL_PSFS_PASS_ON   2
/* php's PSFS_FLAG_* — which kind of call this is. FLUSH_CLOSE is the last one a
 * filter ever gets and the only chance a buffering filter has to emit its tail. */
#define PHL_PSFS_FLAG_NORMAL      0
#define PHL_PSFS_FLAG_FLUSH_INC   1
#define PHL_PSFS_FLAG_FLUSH_CLOSE 2
/* php's STREAM_FILTER_* chain selectors. */
#define PHL_STREAM_FILTER_READ  1
#define PHL_STREAM_FILTER_WRITE 2
#define PHL_STREAM_FILTER_ALL   3
/* stream_filter_append()'s handle carries this magic in the io_private-compatible
 * header every PHL resource opens with; php names the resource "stream filter". */
#define STREAM_FILTER_MAGIC 0xF117E4
/* A filter that has been removed from its chain. A stream keeps its own closed
 * magic because the struct outlives the close; a filter needs one of its own so
 * the header can still say WHICH kind it is after the fact -- that is what lets
 * the last ph7_value naming it hand the memory back instead of parking it on
 * the VM registry until reset. Every probe that reports a closed resource
 * treats it exactly like IO_PRIVATE_CLOSED_MAGIC. */
#define STREAM_FILTER_CLOSED_MAGIC 0xF11DEA
typedef struct phl_bucket phl_bucket;
typedef struct phl_brigade phl_brigade;
typedef struct phl_stream_filter phl_stream_filter;
typedef struct phl_filter_ops phl_filter_ops;
/* stream_filter_register()'s two script-visible handles. php names them
 * `userfilter.bucket brigade` and `userfilter.bucket`. */
#define STREAM_BRIGADE_MAGIC 0xB817AD
#define STREAM_BUCKET_MAGIC  0xB0C4E7
/* One bucket: a run of bytes travelling through a chain. */
struct phl_bucket
{
	SyBlob sData;      /* the bytes */
	phl_bucket *pNext; /* next bucket in the brigade */
	sxu32 nSerial;     /* which bucket this is: an address alone can be reused */
};
struct phl_brigade
{
	phl_bucket *pHead,*pTail;
};
/* The brigade a userland filter() is handed. Both `$in` and `$out` are one of
 * these. They belong to the FILTER rather than to the call, so a script that
 * held one past the call it was handed in still has something in bounds to look
 * at — what it loses is the brigade behind it, which is cleared on the way out
 * and makes a stale handle answer "empty". */
typedef struct phl_brigade_res phl_brigade_res;
struct phl_brigade_res
{
	io_private base;      /* resource header (base.iMagic == STREAM_BRIGADE_MAGIC) */
	ph7_vm *pVm;
	phl_brigade *pBrig;   /* the brigade it stands for, 0 between calls */
	phl_stream_filter *pOwner; /* the filter these bytes live inside */
};
/* What a built-in filter IS. A userland filter has no ops and runs its class. */
struct phl_filter_ops
{
	const char *zName;  /* php's own registered name */
	/* Read the $params argument, once, when the filter is created. A non-zero
	 * answer is php's "filter refused to be created". */
	int (*xCreate)(phl_stream_filter *pFilter,ph7_value *pParams);
	int (*xFilter)(phl_stream_filter *pFilter,phl_brigade *pIn,phl_brigade *pOut,int iFlags);
	void (*xClose)(phl_stream_filter *pFilter);
};
struct phl_stream_filter
{
	io_private base;            /* resource header (base.iMagic == STREAM_FILTER_MAGIC) */
	ph7_vm *pVm;                /* owning VM */
	const phl_filter_ops *pOps; /* built-in behaviour, or 0 for a userland filter */
	SyBlob sName;               /* the name it was CREATED under (a wildcard match keeps the request) */
	SyBlob sCarry;              /* bytes the filter could not encode yet (base64/qp/dechunk) */
	int iState;                 /* per-filter scalar state */
	sxu8 bClosed;               /* the FLUSH_CLOSE call has already been made */
	sxu8 bDead;                 /* it answered ERR_FATAL: the chain is finished */
	int iChain;                 /* PHL_STREAM_FILTER_READ or _WRITE */
	io_private *pDev;           /* the handle it is attached to; 0 once removed */
	phl_stream_filter *pNext;   /* next filter in that chain */
	phl_stream_filter *pRegNext;/* VM registry chain (pVm->pStreamFilter) */
	void *pPriv;                /* per-filter private state, freed by xClose */
	phl_brigade_res sIn,sOut;   /* the two handles filter() is given */
	void *pObj;                 /* userland filter instance (ph7_class_instance*) */
};
/* Brigade plumbing, shared with the userland-filter half. */
PH7_PRIVATE phl_bucket * PH7_FilterBucketNew(ph7_vm *pVm,const void *pData,sxu32 nLen);
PH7_PRIVATE phl_bucket * PH7_FilterBucketPop(phl_brigade *pBrig);
PH7_PRIVATE void PH7_FilterBucketAppend(phl_brigade *pBrig,phl_bucket *pBucket);
PH7_PRIVATE void PH7_FilterBucketFree(ph7_vm *pVm,phl_bucket *pBucket);
PH7_PRIVATE void PH7_FilterBrigadeRelease(ph7_vm *pVm,phl_brigade *pBrig);
/* Run one chain over nLen bytes, appending what came out to pOut. Answers a
 * PHL_PSFS_* code; ERR_FATAL means the stream is finished. */
PH7_PRIVATE int PH7_FilterChainProcess(phl_stream_filter *pHead,
	const void *pData,sxu32 nLen,int iFlags,int iRestFlags,SyBlob *pOut,int *pbUnread);
/* A seek moved the device: a chain that had already been CLOSED at the old end
 * of file has to be able to run again. */
PH7_PRIVATE void PH7_StreamFilterRewound(io_private *pDev);
/* Drop both chains of a handle, flushing the write one while the device is
 * still open (every close path and the io_private reset paths). */
PH7_PRIVATE void PH7_StreamFilterReleaseChains(io_private *pDev);
/* Attach a filter by NAME, php's own failure diagnostics raised from pCtx.
 * Answers the filter, or 0 when there is no such name. */
PH7_PRIVATE phl_stream_filter * PH7_StreamFilterAttach(ph7_vm *pVm,io_private *pDev,
	const char *zName,int nName,int iChain,int bPrepend,ph7_value *pParams,
	ph7_value *pStreamVal);
/* The filter behind a ph7_value, or 0 when the value is not a live one. */
PH7_PRIVATE phl_stream_filter * PH7_StreamFilterFromValue(ph7_value *pVal);
/* Drop every filter this VM created (called from PH7_VmReset). */
PH7_PRIVATE void PH7_StreamFilterVmReset(ph7_vm *pVm);
/* The last ph7_value naming a filter handle -- or one of the two brigade handles
 * that live inside it -- has gone away. Hands the memory back when the chain has
 * let go of it too. */
PH7_PRIVATE void PH7_StreamFilterValueGone(void *pResource);
/* The stream_filter_register()/php_user_filter half. */
PH7_PRIVATE int PH7_builtin_stream_filter_register(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_bucket_make_writeable(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_bucket_append(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_bucket_prepend(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_bucket_new(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_VmInstallStreamFilter(ph7_vm *pVm);
/* Attach the filters a php://filter URL names to the handle it wrapped. */
PH7_PRIVATE int PH7_StreamFilterParseUrl(ph7_vm *pVm,const char *zSpec,int nSpec,
	io_private *pDev,int iChains);
/* php's `$stream` screen: a TypeError for a non-resource and for a closed one. */
PH7_PRIVATE io_private * PH7_StreamHandleArg(ph7_context *pCtx,ph7_value *pArg,int iPos,
	const char *zName,int *pRc);
PH7_PRIVATE void InitIOPrivate(ph7_vm *pVm,const ph7_io_stream *pStream,io_private *pOut);
PH7_PRIVATE void SetIOPrivateOpenedAs(io_private *pDev,const char *zUri,int nUriLen,const char *zMode,int nModeLen);
PH7_PRIVATE void PH7_StreamShutdownClose(ph7_vm *pVm);
PH7_PRIVATE void PH7_StreamShutdownWatch(ph7_vm *pVm,io_private *pDev);
PH7_PRIVATE void PH7_StreamShutdownInstances(ph7_vm *pVm,SySet *pOut);
PH7_PRIVATE int PH7_builtin_glob(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE void PH7_RegisterPsTitleFunctions(ph7_vm *pVm);
PH7_PRIVATE const char * PH7_StreamWrapperLabel(ph7_vm *pVm,const ph7_io_stream *pStream);
PH7_PRIVATE void MarkIOPrivateClosed(io_private *pDev);
PH7_PRIVATE void PH7_StreamReleaseUnopened(ph7_context *pCtx,io_private *pDev);
/* One buffered line off a handle, php's php_stream_get_line: the newline is
 * INCLUDED, nMaxLen (0 = no cap) bounds the bytes handed back and the remainder
 * stays buffered. The pointer is into the handle's own working buffer and the
 * next read invalidates it. */
PH7_PRIVATE ph7_int64 StreamReadLine(io_private *pDev,const char **pzData,ph7_int64 nMaxLen);
/* php's feof(): the end flag, but only once the line readers' look-ahead buffer
 * has been drained -- buffered bytes are not an end, and a userland wrapper is
 * asked the question itself. */
PH7_PRIVATE int PH7_StreamAtEof(io_private *pDev);
/* php's `Read of N bytes failed with errno=...` notice, raised from whichever
 * builtin or METHOD is asking. A no-op unless the last device read failed. */
PH7_PRIVATE void StreamReportReadFailure(ph7_context *pCtx,io_private *pDev);
PH7_PRIVATE int PH7_VfsRawReadFailed(ph7_context *pCtx,const ph7_io_stream *pStream,ph7_int64 nAsk,int iErr);
/* Why PH7_StreamOpenPath() answered 0. It reports nothing itself: fopen() warns
 * and SplFileObject's constructor throws, which is php's own split. */
#define PH7_STREAM_OPEN_OK       0
#define PH7_STREAM_OPEN_NODEVICE 1 /* no wrapper is registered for the scheme */
#define PH7_STREAM_OPEN_FAILED   2 /* the wrapper refused the name (errno is set) */
#define PH7_STREAM_OPEN_NOMEM    3
#define PH7_STREAM_OPEN_BADMODE  4 /* the plain-file wrapper refused the MODE */
PH7_PRIVATE io_private * PH7_StreamOpenPath(ph7_context *pCtx,ph7_value *pPath,
	const char *zMode,int nMode,int bUseInclude,phl_stream_ctx *pCtxRes,
	ph7_value *pCtxArg,int *piErr,const char **pzErrUri);
/* "Failed to open stream" warning helper (vfs.c, errno-based); used by the
 * fopen/opendir/file_* family in vfs_stream.c. */
PH7_PRIVATE void VfsThrowOpenWarning(ph7_context *pCtx,const char *zFile);
/* php_strip_url_passwd(): the name a diagnostic shows for a url, credentials
 * hidden, as three pieces -- zIn[0..nHead), nDots dots, zIn[iTail..nIn). */
PH7_PRIVATE void PH7_VfsStripUrlPasswd(const char *zIn,int nIn,int *pnHead,int *pnDots,int *piTail);
/* php's registered uri parsers, as the http wrapper's `uri_parser_class` names them. */
#define PHL_URI_PARSER_PARSE_URL 0
#define PHL_URI_PARSER_RFC3986   1
#define PHL_URI_PARSER_WHATWG    2
PH7_PRIVATE int PH7_UriParserAccepts(ph7_vm *pVm,int iKind,const char *zUri,int nUri);
/* strerror() for a failed stream OPEN: php's own substitution of ENOENT for
 * ENOTDIR, which belongs to the open and to no other file operation. */
PH7_PRIVATE const char * PH7_VfsOpenStrerror(int iErr);
/* The name and the reason a failed open reports (vfs.c). */
PH7_PRIVATE const char * PH7_VfsOpenFailure(ph7_vm *pVm,const char *zFile,
	const char **pzName,int *pnName);
PH7_PRIVATE void VfsThrowUnknownWrapperWarning(ph7_context *pCtx,const char *zUri);
PH7_PRIVATE const ph7_io_stream * PH7_VfsStreamDeviceOrFile(ph7_context *pCtx,const char **pzUri,int nByte);
PH7_PRIVATE int PH7_VfsEmptyPathRefused(ph7_context *pCtx,int nPath);
/* The separator php's own path expansion writes on this platform. */
#ifdef __WINNT__
#define PH7_PATH_SEP      '\\'
#define PH7_PATH_SEP_STR  "\\"
#else
#define PH7_PATH_SEP      '/'
#define PH7_PATH_SEP_STR  "/"
#endif
PH7_PRIVATE int PH7_VfsPathIsAbsolute(const char *zPath,int nPath);
PH7_PRIVATE void PH7_VfsExpandPath(ph7_context *pCtx,const char *zPath,int nPath,SyBlob *pOut);
/* open_basedir (vfs.c). Allows: 1 when the path may be touched (always, with no
 * restriction set). Refused: 1 once php's warning -- prefixed with zFunc, or the
 * running builtin's name -- is raised and errno is EPERM; the caller then fails
 * the way it would on that errno. Tighten: the ini_set() rule. */
PH7_PRIVATE int PH7_VmBasedirAllows(ph7_vm *pVm,const char *zPath);
PH7_PRIVATE int PH7_VmBasedirRefused(ph7_vm *pVm,const char *zFunc,const char *zPath);
PH7_PRIVATE int PH7_VfsBasedirRefused(ph7_context *pCtx,const char *zPath);
PH7_PRIVATE int PH7_VmBasedirTighten(ph7_vm *pVm,const char *zVal,sxu32 nVal,SyBlob *pOut);
/*
 * One name a directory walk produced, as an OFFSET into the blob that holds
 * them back to back -- the blob grows as the walk does, so a pointer would not
 * survive the next append. It is the shape glob:// keeps its matches in and the
 * shape ext/zip's addGlob()/addPattern() read them back out of.
 */
typedef struct PH7_GlobHit PH7_GlobHit;
struct PH7_GlobHit
{
	sxu32 nOfs;
	sxu32 nLen;
};
/* Every entry of ONE directory, `.` and `..` included and sorted by bytes --
 * php's `php_stream_scandir` with its alphasort comparator, which is what
 * ZipArchive::addPattern() walks. */
PH7_PRIVATE sxi32 PH7_VfsListDir(ph7_vm *pVm,const char *zDir,int nDir,SyBlob *pHit,SySet *pSet);
/* A wrapper's own reason for refusing the open in flight, which is what php
 * prints after "Failed to open stream:" instead of an errno. Set from an xOpen
 * body; PH7_StreamOpenHandle() re-arms the default before every open. */
PH7_PRIVATE void PH7_StreamSetOpenError(ph7_vm *pVm,const char *zReason);
/* ...for a reason built in a buffer of the caller's own: copied, not pointed at. */
PH7_PRIVATE void PH7_StreamSetOpenErrorCopy(ph7_vm *pVm,const char *zReason);
/* The same, for php's `"Cls::method" call failed`: a userland wrapper's refusal
 * names the call that made it, so the sentence is built and copied. */
/* The mode string the open in flight was asked with, or the flags spelled php's way. */
PH7_PRIVATE int PH7_StreamOpenModeSpelling(ph7_vm *pVm,int iMode,char *zOut,int nOut);
PH7_PRIVATE void PH7_StreamSetOpenErrorCall(ph7_vm *pVm,const char *zClass,const char *zMethod);
PH7_PRIVATE void VfsThrowNoDeviceWarning(ph7_context *pCtx,const char *zUri,int bDir);
PH7_PRIVATE int PH7_VfsStatDoubleUp(ph7_value *pIn,ph7_value *pOut);
PH7_PRIVATE int PH7_VfsStatFill(ph7_value *pArray,ph7_value *pWorker,const ph7_int64 *aVal);
PH7_PRIVATE int PH7_VfsStatFromFd(int iFd,ph7_value *pArray,ph7_value *pWorker);
PH7_PRIVATE const char * VfsStrerror(int iErr);
/* Stream-device predicates (vfs_io_driver.c) */
PH7_PRIVATE int is_php_stream(const ph7_io_stream *pStream);
PH7_PRIVATE int is_data_stream(const ph7_io_stream *pStream);
/* Which php:// sub-stream a handle opened (PH7_IO_STREAM_*, 0 when unknown).
 * stream_get_meta_data() names MEMORY, TEMP and STDIO apart, and the device
 * itself is the only place that knows. */
PH7_PRIVATE int PH7_PhpStreamKind(void *pHandle);
/* Has a php://temp handle handed out its last byte? php's temp stream copies its
 * inner memory stream's eof, so it reports the end one read EARLIER than a bare
 * php://memory; 0 for every other device. */
PH7_PRIVATE int PH7_PhpStreamTempDrained(void *pHandle);
/* The handle a php://filter proxy wraps, or 0 for any other php:// stream. */
PH7_PRIVATE io_private * PH7_PhpStreamInner(void *pHandle);
/* That handle, or pDev itself when it is not a proxy. */
PH7_PRIVATE io_private * PH7_StreamUnwrap(io_private *pDev);
/* Where the SCRIPT is on a handle: the device position less what was read ahead. */
PH7_PRIVATE ph7_int64 PH7_StreamLogicalTell(io_private *pDev);
/* php's cast prologue: seek a seekable stream to the script's position and drop
 * its buffer; answers the buffered bytes a stream that cannot seek loses. */
PH7_PRIVATE ph7_int64 PH7_StreamCastSync(io_private *pDev);
/* Seek the stream a php://filter proxy wraps, in the same model. */
PH7_PRIVATE int PH7_StreamSeekWrapped(io_private *pDev,ph7_int64 iOfft,int whence);
/* The POSIX descriptor behind an open handle, or -1 for a device that has none
 * (a memory buffer, a data:// payload, a userland wrapper) and on Windows,
 * where the file devices carry a HANDLE instead. Only the settings php applies
 * AT the descriptor need it. */
PH7_PRIVATE int PH7_StreamPosixFd(io_private *pDev);
PH7_PRIVATE int PH7_StreamPosixFdOf(const ph7_io_stream *pStream,void *pHandle);
PH7_PRIVATE int PH7_StreamFdLock(int fd,int lock_type);
/* Is this a handle php's plain-files device would own: a file, a pipe, a
 * standard stream? */
PH7_PRIVATE int PH7_StreamIsPlainDevice(io_private *pDev);
/* The `stream_type` label a handle reports (STDIO / MEMORY / TEMP / Input /
 * RFC2397 / dir / user-space / a transport's), which is what ext/posix names in
 * php's "Could not use stream of type '%s'". */
PH7_PRIVATE const char * PH7_StreamTypeLabel(io_private *pDev);
/* 1 / 0 / -1 ("ask the device instead"): can this handle report a position?
 * php's stream_get_meta_data() `seekable` is exactly this question. */
PH7_PRIVATE int PH7_StreamHandleCanSeek(io_private *pDev);
/* The php:// sub-streams, as PH7_PhpStreamKind() reports them. */
#define PH7_IO_STREAM_STDIN  1 /* php://stdin */
#define PH7_IO_STREAM_STDOUT 2 /* php://stdout */
#define PH7_IO_STREAM_STDERR 3 /* php://stderr */
#define PH7_IO_STREAM_OUTPUT 4 /* php://output */
#define PH7_IO_STREAM_MEMORY 5 /* php://memory, php://temp, and data:// payloads */
#define PH7_IO_STREAM_FILTER 6 /* php://filter/…/resource=… — a stream wrapped around another */
/* php://input — the REQUEST BODY. There is none under a command line, and php's
 * CLI answers an empty stream for it rather than reading standard input (the
 * body a `php x.php < file` supplies arrives through STDIN, and php://input
 * stays ""). It runs on the memory machinery, so it is seekable and can be read
 * twice, and it differs from php://memory in exactly four answers: fflush() is
 * FALSE, fstat() is FALSE, ftruncate() is unsupported, and its metadata names
 * it `Input`. */
#define PH7_IO_STREAM_INPUT  7
/*
 * How far php's directory stream advances per entry read: one
 * `php_stream_dirent`, which is `char d_name[MAXPATHLEN]` plus the `d_type`
 * byte. php's MAXPATHLEN is PATH_MAX where the platform has one and a flat 2048
 * on Windows; both numbers were read back from the two php builds rather than
 * assumed (`readdir($d); ftell($d)` answers 4097 here and 2049 there). It is the
 * only thing ftell() on a directory handle reports, and fseek()/rewind() rewind
 * the directory WITHOUT putting it back.
 */
#ifndef __WINNT__
#include <limits.h>    /* PATH_MAX, which is where php's MAXPATHLEN comes from */
#endif
#ifdef __WINNT__
#define PHL_DIR_RECORD 2049            /* php's win32 MAXPATHLEN is 2048 */
#elif defined(PATH_MAX)
#define PHL_DIR_RECORD (PATH_MAX + 1)  /* php takes MAXPATHLEN from PATH_MAX */
#else
#define PHL_DIR_RECORD 4097
#endif
PH7_PRIVATE int PH7_Utf8Read(
  const unsigned char *z,         /* First byte of UTF-8 character */
  const unsigned char *zTerm,     /* Pretend this byte is 0x00 */
  const unsigned char **pzNext    /* Write first byte past UTF-8 char here */
);
PH7_PRIVATE sxi32 PH7_Utf8ReadStrict(const unsigned char *z,sxu32 n,sxu32 *pLen);
/* parse.c function prototypes */
PH7_PRIVATE int PH7_IsLangConstruct(sxu32 nKeyID,sxu8 bCheckFunc);
/* PH7_ReservedWordKind(): what php's grammar does with a reserved word at the
 * head of an operand. */
#define PH7_RSV_NONE    0  /* not reserved: a name */
#define PH7_RSV_STRAY   1  /* opens no operand: php names the word itself */
#define PH7_RSV_PAREN   2  /* opens a construct that must go on with '(' */
#define PH7_RSV_FUNC    3  /* fn / function: '(' or '&' must follow */
#define PH7_RSV_NEW     4  /* new: a class reference must follow */
#define PH7_RSV_PREFIX  5  /* takes an operand on its right */
#define PH7_RSV_STATIC  6  /* static: '::', `new static`, a static closure */
#define PH7_RSV_OPERAND 7  /* exit / die / yield: an operand of its own */
#define PH7_RSV_MAGIC   8  /* __LINE__, __CLASS__...: a constant of its own, never a name */
PH7_PRIVATE int PH7_ReservedWordKind(const SyToken *pTok);
PH7_PRIVATE sxi32 PH7_ExprMakeTree(ph7_gen_state *pGen,SySet *pExprNode,ph7_expr_node **ppRoot);
PH7_PRIVATE int PH7_ExprContainsNullsafe(ph7_expr_node *pNode);
PH7_PRIVATE int PH7_ExprChainHasNullsafe(ph7_expr_node *pNode);
PH7_PRIVATE int PH7_ExprNodeIsThis(ph7_expr_node *pNode);
PH7_PRIVATE int PH7_ExprNodeIsClassConst(ph7_expr_node *pNode);
PH7_PRIVATE int PH7_ExprIsModifiableValue(ph7_expr_node *pNode);
PH7_PRIVATE SyToken * PH7_ExprTokenInStream(ph7_gen_state *pGen,SyToken *pTok);
PH7_PRIVATE int PH7_TokIsHaltCompiler(const SyToken *pTok);
PH7_PRIVATE int PH7_TokIsShortEcho(const SyToken *pTok);
PH7_PRIVATE SyToken * PH7_ExprTargetOpensNoVariable(ph7_expr_node *pTarget,const char **pzTail);
PH7_PRIVATE SyToken * PH7_ExprTokenOpensNoVariable(SyToken *pMin,SyToken *pMax,const char **pzTail);
PH7_PRIVATE int PH7_ExprSpanCrossesBrackets(const SyToken *pOpen,const SyToken *pClose);
PH7_PRIVATE sxi32 PH7_ExprOperandNotAVariable(ph7_gen_state *pGen,ph7_expr_node *pOperand);
/* OP_STORE_REF / OP_STORE_IDX_REF iP1 bit 1: the reference SOURCE was written as a
 * CALL. php's compiler records the same thing (ZEND_RETURNS_FUNCTION) so the bind
 * can raise `Only variables should be assigned by reference` when the callee did
 * not return by reference. Bit 0 stays STORE_IDX_REF's "a key is on the stack". */
#define PH7_STOREREF_CALLSRC 0x02
/* OP_STORE_REF iP1 bit 2: the bind that NAMES a destructuring source written as a
 * call (GenStateNameListSource). When the call did not return a reference, the
 * fresh slot is remembered in ph7_vm.nListSrcNonRef: a by-reference fetch out of
 * it is php's notice-and-read (VM_IDX_CTX_LIST_W_CALL). */
#define PH7_STOREREF_LISTSRC 0x04
/* Context bits for GenStateWriteTargetCheck — php's write-target rules are the
 * same everywhere except for these two distinctions. */
#define PH7_WTC_UNSET   0x01 /* `unset()`: the $this refusal takes its own wording */
#define PH7_WTC_REFSRC  0x02 /* the SOURCE of `=&`: php compiles it in write context
                              * (so a temporary base is still refused) but never runs
                              * zend_ensure_writable_variable over it, which is why
                              * `$r =& f()` is legal where `f() =& $x` is not */
#define PH7_WTC_RMW     0x04 /* a READ-MODIFY-WRITE target -- `+=`, `.=`, `++`, `--`.
                              * php's `$this` rule belongs to the ASSIGNMENT compiler
                              * (zend_compile_assign / assign_ref), so `$this += 1` and
                              * `$this++` compile and fail at RUN time on the operand
                              * types instead. The temporary and call rules still apply:
                              * `(new A)->p++` is refused exactly as `= 1` is. */
#define PH7_WTC_THISSRC 0x08 /* an ARRAY LITERAL's `&$x` element. php compiles it in
                              * write context -- `[&f()]` is its "Can't use function
                              * return value in write context" -- but the element only
                              * takes a REFERENCE to the slot, it never re-points it, so
                              * `$this` is legal there and writing through the element
                              * leaves the receiver alone. `[&$this, 'cmp']` is how the
                              * pre-5.4 callable idiom is spelled and phpseclib's SFTP
                              * still writes it. */
#define PH7_WTC_LIST    0x10 /* a list() / `[...] =` element: php parsed it as an array entry,
                              * so a construct there is its COMPILE error, not a parse one */
PH7_PRIVATE sxi32 GenStateWriteTargetCheck(ph7_gen_state *pGen,ph7_expr_node *pTarget,int iCtx);
PH7_PRIVATE void PH7_ExprSubtreeSpan(ph7_expr_node *pNode,SyToken **ppMin,SyToken **ppMax);
PH7_PRIVATE sxi32 PH7_GetNextExpr(SyToken *pStart,SyToken *pEnd,SyToken **ppNext);
PH7_PRIVATE void PH7_DelimitNestedTokens(SyToken *pIn,SyToken *pEnd,sxu32 nTokStart,sxu32 nTokEnd,SyToken **ppEnd);
/* TRUE when a KEYWORD token opens `[static] fn[&](…) =>` rather than naming a
 * variable/member/label ($fn, $o->fn, C::fn, \A\fn, f(fn: 1)). Every raw-token
 * lookahead that has to step over an arrow function must ask this first; the
 * test is positional, so a MALFORMED `fn` still reaches the arrow parser and
 * keeps php's `expecting "("`. */
PH7_PRIVATE int PH7_TokenOpensArrowFunc(SyToken *pStart,SyToken *pTok,SyToken *pEnd);
/* TRUE when a name token touches the `$` before it (`$x`, not `$ x`). */
PH7_PRIVATE int PH7_TokenFollowsDollar(SyToken *pName);
/* Is an attribute group keyed to pTok, the token right after it? */
PH7_PRIVATE int PH7_GenAttrKeyedTo(ph7_gen_state *pGen,SyToken *pTok);
PH7_PRIVATE int PH7_GenAttrStrayAt(ph7_gen_state *pGen,SyToken *pTok,const char *zWant,sxi32 *pRc);
PH7_PRIVATE int PH7_GenOperandGroupRefused(ph7_gen_state *pGen,SyToken *pTok,sxi32 *pRc);
PH7_PRIVATE sxi32 PH7_GenEmptyValueError(ph7_gen_state *pGen,SyToken *pTok);
PH7_PRIVATE SyToken * PH7_GenEmptyGroupBefore(ph7_gen_state *pGen,SyToken *pTok);
PH7_PRIVATE sxi32 PH7_GenInlineHtmlError(ph7_gen_state *pGen,const SyToken *pRaw,const char *zExpect);
PH7_PRIVATE sxi32 PH7_GenScanHookList(ph7_gen_state *pGen,SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE ph7_trivia * PH7_GenAttrKeyedGroup(ph7_gen_state *pGen,SyToken *pTok);
/* What a token no expression takes is refused wanting, by its position. */
PH7_PRIVATE const char * PH7_ExprStrayTokenTail(ph7_gen_state *pGen,SyToken *pTok,int bAfterOperand);
/* Read every match, closure, arrow function or anonymous class body among apNode[0..iUpTo) for its grammar. */
PH7_PRIVATE sxi32 PH7_ExprProbeBodiesBefore(ph7_gen_state *pGen,ph7_expr_node **apNode,sxi32 iUpTo);
/* Whether pTok can open an operand: what a prefix construct needs on its right. */
PH7_PRIVATE int PH7_ExprTokenOpensOperand(const SyToken *pTok);
PH7_PRIVATE int PH7_ExprEmptyGroupAt(ph7_gen_state *pGen,const SyToken *pOpen);
PH7_PRIVATE int PH7_ExprByRefOperandRefused(const SyToken *pTok,const SyToken *pEnd);
/* Read [pStart,pEnd) as an expression for its syntax alone; SXERR_SYNTAX when it spoke. */
PH7_PRIVATE sxi32 PH7_GenProbeExprSyntax(ph7_gen_state *pGen,SyToken *pStart,SyToken *pEnd,const char *zCloser);
/* Past one declaration-header name (`A`, `A\B`, `\A\B`) at p, or 0 when there is none. */
PH7_PRIVATE SyToken * PH7_GenSkipHeaderName(SyToken *p,SyToken *pEnd);
/* The `->`/`?->`/`::`/`[`/`(` written after the `)` of an isset/empty/eval/exit at pKw, or 0. */
PH7_PRIVATE SyToken * PH7_ExprConstructDereferenced(ph7_gen_state *pGen,SyToken *pKw);
/* php's refusal of an anonymous class header that does not run into its `{`. */
PH7_PRIVATE int PH7_GenAnonClassHeaderFails(ph7_gen_state *pGen,SyToken *pLast,SyToken *pEnd,sxi32 *pRc);
PH7_PRIVATE const ph7_expr_op * PH7_ExprExtractOperator(SyString *pStr,SyToken *pLast);
PH7_PRIVATE sxi32 PH7_ExprFreeTree(ph7_gen_state *pGen,SySet *pNodeSet);
/* compile.c function prototypes */
PH7_PRIVATE ProcNodeConstruct PH7_GetNodeHandler(sxu32 nNodeType);
PH7_PRIVATE sxi32 PH7_CompileLangConstruct(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileBareExit(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileYield(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileVariable(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileLiteral(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileNumLiteral(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileFccMarker(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileSimpleString(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileString(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileHereDoc(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileNowDoc(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileArray(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileShortArray(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileList(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileShortList(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileAnnonFunc(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileAnnonClass(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE int GenStateIsReadonly(SyToken *pTok);
PH7_PRIVATE int GenStateStartsReadonlyAnonClass(SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE int GenStateStartsClosureExpr(SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE sxi32 PH7_CompileArrowFunc(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileMatch(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileThrowExpr(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_InitCodeGenerator(ph7_vm *pVm,ProcConsumer xErr,void *pErrData);
PH7_PRIVATE sxi32 PH7_ResetCodeGenerator(ph7_vm *pVm,ProcConsumer xErr,void *pErrData);
PH7_PRIVATE void PH7_CompilerSaveState(ph7_vm *pVm,ph7_gen_state *pSaved,ProcConsumer xErr,void *pErrData);
PH7_PRIVATE void PH7_CompilerRestoreState(ph7_vm *pVm,ph7_gen_state *pSaved);
PH7_PRIVATE sxi32 PH7_GenCompileError(ph7_gen_state *pGen,sxi32 nErrType,sxu32 nLine,const char *zFormat,...);
PH7_PRIVATE sxi32 PH7_GenSyntaxError(ph7_gen_state *pGen,SyToken *pTok,const char *zExpecting);
PH7_PRIVATE int GenStateIsParentHookCallAt(SyToken *p,SyToken *pEnd);
PH7_PRIVATE int GenStateParentHookCallShape(SyToken *p,SyToken *pEnd,SyString *pProp,SyToken **ppKind);
PH7_PRIVATE sxi32 PH7_GenParentHookMisplaced(ph7_gen_state *pGen,SyToken *pAt,const SyString *pProp,const SyString *pKind);
PH7_PRIVATE int PH7_GenOpenBracketAtEof(ph7_gen_state *pGen,char *pcOpen,sxu32 *pnLine);
PH7_PRIVATE int GenStateParamsRanOutFail(ph7_gen_state *pGen);
PH7_PRIVATE int GenStateParamsReadFail(ph7_gen_state *pGen,SyToken *pListEnd);
typedef struct ph7_params_shape ph7_params_shape;
struct ph7_params_shape {
	sxu32 nArg;     /* parameters the list holds */
	sxi32 iFlags;   /* the first one's VM_FUNC_ARG_* flags */
	int bTyped;     /* ...it is typed */
	int bDefault;   /* ...it has a default value */
	SyString sName; /* ...its name (the list's own tokens) */
};
PH7_PRIVATE int PH7_GenHeredocIndentRefused(ph7_gen_state *pGen,SyToken *pTok,sxi32 *pRc);
PH7_PRIVATE int GenStateParamsShape(ph7_gen_state *pGen,SyToken *pListEnd,ph7_params_shape *pShape);
PH7_PRIVATE int PH7_OsStackBounds(const char **pzLow,const char **pzHigh);
PH7_PRIVATE int PH7_GenStackExhausted(ph7_gen_state *pGen,int bCompiling);
PH7_PRIVATE sxi32 PH7_GenUnmatchedCloser(ph7_gen_state *pGen,SyToken *pTok);
PH7_PRIVATE int PH7_TokIsFqScopeWord(const SyToken *pSep,const SyToken *pEnd);
PH7_PRIVATE int PH7_TokIsEnumKeyword(const SyToken *pTok,const SyToken *pEnd);
PH7_PRIVATE int GenStateTokensGlued(SyToken *pA,SyToken *pB);
PH7_PRIVATE int PH7_GenFqScopeWordRefused(ph7_gen_state *pGen,const SyToken *pSep,const SyToken *pEnd,sxi32 *pRc);
PH7_PRIVATE int PH7_GenCloserRefused(ph7_gen_state *pGen,SyToken *pTok);
#define PH7_PROBE_SPLIT_COMMA 1 /* PH7_GenProbeBeforeCrossedCloser: an element ends at a comma */
#define PH7_PROBE_SPLIT_ARROW 2 /* ...and at a `=>` */
#define PH7_PROBE_LABELS      4 /* ...and may open on a named argument's `label:` */
#define PH7_PROBE_TARGETS     8 /* ...and a nested `list(...)` is a target, not an expression */
PH7_PRIVATE sxi32 PH7_GenProbeListElements(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pUpTo,int iSplit,const char *zCloser);
PH7_PRIVATE sxi32 PH7_GenProbeBeforeCrossedCloser(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pTo,int iSplit,const char *zCloser);
PH7_PRIVATE sxi32 PH7_GenNameLookahead(ph7_gen_state *pGen,SyToken *pNext,const char *zWant);
PH7_PRIVATE const char *PH7_GenStrayStatementTail(ph7_gen_state *pGen);
PH7_PRIVATE void PH7_GenCarryBraces(ph7_gen_state *pGen);
PH7_PRIVATE void PH7_GenMergeOpenChunks(ph7_gen_state *pGen,SySet *pTokenSet,const SyToken *pChunk);
PH7_PRIVATE sxu32 PH7_GenChunkCloseLine(const SyToken *pRaw);
PH7_PRIVATE int PH7_GenFoldOperand(ph7_gen_state *pGen,sxu32 nFirst,int bCastsFold,ph7_value *pOut);
PH7_PRIVATE void PH7_GenMarkConstExpr(ph7_gen_state *pGen,sxu32 nFirst);
PH7_PRIVATE int PH7_GenFoldsCompiled(ph7_gen_state *pGen,SySet *pBc,ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_GenNameFoldArray(ph7_gen_state *pGen,sxu32 nFirst,sxu32 nLine);
PH7_PRIVATE int PH7_GenRangeIsConstant(ph7_gen_state *pGen,sxu32 nFirst);
PH7_PRIVATE int PH7_TokenIsInlineText(const SyToken *pTok);
PH7_PRIVATE sxi32 PH7_CompileScript(ph7_vm *pVm,SyString *pScript,sxi32 iFlags);
/* constant.c function prototypes */
PH7_PRIVATE void PH7_RegisterBuiltInConstant(ph7_vm *pVm);
PH7_PRIVATE void PH7_MarkDeprecatedConstants(ph7_vm *pVm);
PH7_PRIVATE SySet * PH7_ConstAttrs(ph7_vm *pVm,ph7_constant *pCons);
/* vm.c reference/frame internals shared with vm_builtin_var.c */
/* vm_gc.c -- the cycle collector */
PH7_PRIVATE void PH7_GcInit(ph7_vm *pVm);
PH7_PRIVATE void PH7_GcResetBuffer(ph7_vm *pVm);
PH7_PRIVATE void PH7_GcRelease(ph7_vm *pVm);
PH7_PRIVATE void PH7_GcPossibleRoot(ph7_vm *pVm,void *pCont,int bMap);
PH7_PRIVATE void PH7_GcForget(ph7_vm *pVm,void *pCont,int bMap);
PH7_PRIVATE sxu32 PH7_GcCollect(ph7_vm *pVm);
/* vm.c -- lifetime of a run-time closure's per-instantiation ph7_vm_func */
PH7_PRIVATE ph7_vm_func * PH7_VmRuntimeClosure(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE void PH7_VmClosureFuncRef(ph7_vm_func *pFunc);
PH7_PRIVATE void PH7_VmClosureFuncUnref(ph7_vm *pVm,ph7_vm_func *pFunc);
PH7_PRIVATE ph7_vm_func * PH7_VmClosureInstanceRef(ph7_vm *pVm,ph7_class_instance *pObj,int iDelta);
PH7_PRIVATE int PH7_VmClosureNamesFunc(ph7_vm *pVm,ph7_class_instance *pObj,ph7_vm_func *pFunc);
PH7_PRIVATE ph7_vm_func * PH7_VmClosureDupForClone(ph7_vm *pVm,ph7_class_instance *pClone);
PH7_PRIVATE void PH7_VmPurgeDeadClosures(ph7_vm *pVm);
PH7_PRIVATE SyHashEntry * PH7_VmSuperGet(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE void PH7_VmSuperNote(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE void PH7_VmSuperNamed(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE void PH7_VmArrangeGlobals(ph7_vm *pVm);
PH7_PRIVATE const char * PH7_VmUndefinedVarFmt(ph7_vm *pVm,const SyString *pName);
PH7_PRIVATE void PH7_VmSuperSetUndef(ph7_vm *pVm,sxu32 nIdx,int bUndef);
PH7_PRIVATE sxi32 PH7_VmSuperUnset(ph7_vm *pVm,const char *zName,sxu32 nByte);
PH7_PRIVATE ph7_value * PH7_VmGlobalArgv(ph7_vm *pVm);
PH7_PRIVATE double PH7_VmNowFloat(ph7_vm *pVm);
/* The reference table asks its questions BY SLOT: a slot that answers from its word
 * has no record for a caller to hold, so there is no VmRefObjExtract any more. */
PH7_PRIVATE int PH7_VmSlotDropIfBare(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxu32 PH7_VmSlotEntryCount(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxu32 PH7_VmSlotNodeCount(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxu32 PH7_VmSlotPinCount(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotKeepPinned(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotRegistered(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotSoleNodeIs(ph7_vm *pVm,sxu32 nIdx,ph7_hashmap_node *pNode);
PH7_PRIVATE void PH7_VmSlotUnlink(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int VmDropFrameLocalSlot(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void VmDropFrameRefEntry(ph7_vm *pVm,sxu32 nIdx,SyHashEntry *pEntry);
PH7_PRIVATE sxu32 PH7_VmSlotHolderCount(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotSelfPinned(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotWasShared(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxi32 VmIncDecTypedOverflow(ph7_vm *pVm,sxu32 nIdx,int bInc);
PH7_PRIVATE int PH7_VmSlotDropOwnerHold(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void PH7_VmPinRefSource(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void PH7_VmAttrDropSlotHold(ph7_vm *pVm,sxi32 iState,sxu32 nIdx);
PH7_PRIVATE void PH7_VmReleaseUnheldSlot(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void PH7_VmSlotVecHold(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void PH7_VmSlotVecToNode(ph7_vm *pVm,sxu32 nIdx,ph7_hashmap_node *pNode);
PH7_PRIVATE void PH7_VmSlotVecRelease(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotVecHeld(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotVecSole(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void PH7_VmRebindVarSlot(ph7_vm *pVm,VmFrame *pFrame,SyHashEntry *pEntry,
	const char *zName,sxu32 nByte,sxu32 nIdx);
PH7_PRIVATE void PH7_VmBindVarSlot(ph7_vm *pVm,VmFrame *pFrame,const char *zName,sxu32 nByte,
	sxu32 nIdx);
PH7_PRIVATE int PH7_VmVarNameIsInternal(const char *zName,sxu32 nByte);
/* vm_builtin_var.c function prototypes (rows stay in vm.c's aVmFunc[]) */
PH7_PRIVATE sxi32 VmUnsetVarByName(ph7_vm *pVm,VmFrame *pFrame,const char *zName,sxu32 nByte);
PH7_PRIVATE sxi32 VmUnsetVarByNameEx(ph7_vm *pVm,VmFrame *pFrame,const char *zName,sxu32 nByte,int bNameGuard);
PH7_PRIVATE int vm_builtin_isset(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_unset(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_defined_vars(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_gettype(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_debug_type(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_settype(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_resource_id(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_resources(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_resource_type(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_var_dump(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_print_r(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_var_export(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm_builtin_lang.c function prototypes (rows stay in vm.c's aVmFunc[]) */
PH7_PRIVATE sxi32 VmClassConstEvalOnDemand(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE void VmDeprecatedConstNotice(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pMember);
PH7_PRIVATE void VmNoDiscardWarn(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass);
PH7_PRIVATE void VmNoDiscardWarnAs(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass,const SyString *pCalled);
PH7_PRIVATE ph7_value * VmEnumCaseBackingValue(ph7_vm *pVm,ph7_class_attr *pCase);
PH7_PRIVATE sxi32 VmEnumMaterialize(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE sxi32 VmEnumMaterializeAll(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE void VmExpandConstantWithNotice(ph7_vm *pVm,ph7_constant *pCons,ph7_value *pOut);
PH7_PRIVATE sxi32 VmExpandConstantOnce(ph7_vm *pVm,ph7_constant *pCons,ph7_value *pOut);
PH7_PRIVATE SyHashEntry * PH7_VmConstantFetch(ph7_vm *pVm,const char *zName,sxu32 nName,int bStripLead);
PH7_PRIVATE void VmTrackOutput(ph7_vm *pVm, sxu32 nLen);
PH7_PRIVATE void PH7_VmRunHeaderCallback(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmOutputReached(ph7_vm *pVm, ProcConsumer xCons);
PH7_PRIVATE void PH7_VmObStartup(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmObCaptureBegin(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmObRefuseCapture(ph7_context *pCtx);
PH7_PRIVATE void PH7_VmObCaptureEnd(ph7_vm *pVm,int iLevel,SyBlob *pTake);
PH7_PRIVATE void PH7_VmIniRequestStartupWarning(ph7_vm *pVm,const char *zMsg);
PH7_PRIVATE int PH7_VmOutputOrigin(ph7_vm *pVm,SyString *pFile,sxu32 *pnLine);
PH7_PRIVATE int PH7_VmSessionOrigin(ph7_vm *pVm,SyString *pFile,sxu32 *pnLine);
PH7_PRIVATE void PH7_VmSetSessionOrigin(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmAppendWhere(ph7_vm *pVm,SyBlob *pMsg,int bSessionActive);
PH7_PRIVATE ph7_value * VmExtractMemObj(ph7_vm *pVm,const SyString *pName,int bDup,int bCreate);
PH7_PRIVATE ph7_value * PH7_VmExtractVarSlot(ph7_vm *pVm,const SyString *pName,int bCreate,sxu32 nSlot,const VmInstr *aCode);
/* Is a store to this slot filtered at all? The screen in front of every hTypedSlot
 * lookup on a hot path; a false answer is final, a true one still asks the table.
 * With the bitmap disabled it degrades to the emptiness test every one of those
 * call sites used before it existed, which over-answers and never under-answers. */
#define PH7_VM_STORE_FILTERED(pVm,nIdx) \
	((pVm)->bFilterBitsOff \
	 ? SyHashTotalEntry(&(pVm)->hTypedSlot) > 0 \
	 : ((nIdx) < (pVm)->nFilterBits \
	    && ((pVm)->pFilterBits[(nIdx) >> 3] & (1 << ((nIdx) & 7))) != 0))
PH7_PRIVATE void VmVarMemoFlush(VmFrame *pFrame);
/* D1 commit 2: deferred-lvalue-path capture (built by the LOAD_IDX/MEMBER record modes) */
PH7_PRIVATE VmDeferredPath * VmDeferPathNew(ph7_vm *pVm,int eRoot,sxu32 nRootIdx,const SyString *pName);
PH7_PRIVATE VmDeferredPath * VmDeferPathNewPrefetch(ph7_vm *pVm,int nKind,ph7_class *pClass,
	const SyString *pName,ph7_value *pVal);
PH7_PRIVATE sxi32 VmDeferPathPushElem(VmDeferredPath *pPath,ph7_value *pKey);
PH7_PRIVATE sxi32 VmDeferPathPushAppend(VmDeferredPath *pPath);
PH7_PRIVATE sxi32 VmDeferPathPushProp(VmDeferredPath *pPath,const SyString *pName);
PH7_PRIVATE void VmFreeDeferredPath(VmDeferredPath *pPath);
PH7_PRIVATE VmCoalStrOff * VmCoalStrOffNew(ph7_vm *pVm,ph7_value *pKey);
PH7_PRIVATE void VmFreeCoalStrOff(VmCoalStrOff *pCoal);
PH7_PRIVATE VmMagicCall * VmMagicCallNew(ph7_vm *pVm,ph7_class_instance *pRecv,
	ph7_class *pClass,const SyString *pName);
PH7_PRIVATE void VmFreeMagicCall(VmMagicCall *pPend);
PH7_PRIVATE void VmExpandUserConstant(ph7_value *pVal,void *pUserData);
PH7_PRIVATE int PH7_VmConstantNameTaken(ph7_vm *pVm,const char *zName,sxu32 nLen);
PH7_PRIVATE ph7_class * VmExtractEnumClass(ph7_vm *pVm,ph7_value *pName);
PH7_PRIVATE int vm_builtin_compact(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_constant(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_define(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_defined(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_enum_cases(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_enum_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_enum_from(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_enum_tryfrom(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_exit(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_extract(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_defined_constants(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_getrandmax(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_parse_url(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_ph7_credits(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_php_sapi_name(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_php_ini_loaded_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_browser(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_php_ini_scanned_files(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_phpversion(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_extension_loaded(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_loaded_extensions(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm_extension.c -- the extension partition every internal name is placed in */
PH7_PRIVATE const char * PH7_VmExtensionName(int iExt);
PH7_PRIVATE int PH7_VmExtensionLookup(const char *zName,int nName);
PH7_PRIVATE int PH7_VmExtensionIsLoaded(ph7_vm *pVm,const char *zName,int nName);
PH7_PRIVATE int PH7_VmExtOfFunc(const char *zName,int nName);
PH7_PRIVATE int PH7_VmExtOfClass(const char *zName,int nName);
PH7_PRIVATE int PH7_VmExtOfConstant(const char *zName,int nName);
PH7_PRIVATE int PH7_VmExtOfIni(const char *zName,int nName);
#define PH7_EXT_KIND_FUNC   0
#define PH7_EXT_KIND_CLASS  1
#define PH7_EXT_KIND_CONST  2
#define PH7_EXT_KIND_INI    3
PH7_PRIVATE int PH7_VmExtWalk(int iExt,int iKind,int (*xVisit)(const char *,int,void *),void *pData);
PH7_PRIVATE int PH7_VmInternalNameExists(ph7_vm *pVm,int iKind,const char *zName,int nName);
PH7_PRIVATE int PH7_VmExtWalkDep(int iExt,int (*xVisit)(const char *,const char *,void *),void *pData);
#define PH7_EXT_CORE 0        /* the engine itself; every other id is vm_extension_names.h's */
#define PH7_EXT_MAX  64        /* a caller's per-extension scratch bound; the table is far under it */
PH7_PRIVATE int PH7_VmExtHasName(int iKind,const char *zName,int nName);
PH7_PRIVATE int PH7_VmExtensionCount(void);
PH7_PRIVATE int PH7_VmExtensionAvailable(int iExt);
PH7_PRIVATE int vm_builtin_get_extension_funcs(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_print(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_rand(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_random_bytes(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_random_int(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_uniqid(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm.c frame/backtrace internals shared with vm_builtin_error.c */
PH7_PRIVATE VmFrame * VmSkipExceptionFrames(VmFrame *pFrame);
PH7_PRIVATE void VmBuildBacktrace(ph7_vm *pVm,sxi32 iOptions,sxi32 iLimit,ph7_value *pList);
PH7_PRIVATE void PH7_GenAppendFatalTrace(ph7_vm *pVm,SyBlob *pOut,int iTraceKind);
PH7_PRIVATE void PH7_VmTraceToString(ph7_vm *pVm,ph7_value *pTrace,int bMainMarker,SyBlob *pOut);
PH7_PRIVATE int PH7_VmAppendTraceScalar(ph7_vm *pVm,SyBlob *pOut,ph7_value *pArg,sxi64 nMax);
PH7_PRIVATE void PH7_VmCbScreenEnter(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmCbScreenLeave(ph7_vm *pVm);
PH7_PRIVATE int PH7_BuiltinMethodParamIsSensitive(ph7_class *pClass,const SyString *pMethod,sxu32 iPos);
PH7_PRIVATE int PH7_BuiltinParamIsSensitive(const SyString *pName,sxu32 iPos);
PH7_PRIVATE void PH7_VmFrameActualArgs(ph7_vm *pVm,VmFrame *pFrame,ph7_value *pArray,int bNamedExtras);
/* vm_builtin_error.c function prototypes (rows stay in vm.c's aVmFunc[]) */
PH7_PRIVATE int vm_builtin_assert(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_debug_backtrace(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_debug_print_backtrace(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_error_clear_last(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_error_get_last(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_error_log(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE void PH7_VmErrSilenceOpen(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmErrSilenceUnwind(ph7_vm *pVm,int nDepth);
PH7_PRIVATE int vm_builtin_error_reporting(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_error_handler(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_exception_handler(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_restore_error_handler(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_restore_exception_handler(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_set_error_handler(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_set_exception_handler(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_trigger_error(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* Autoload-callback record (spl_autoload_register in vm_include.c; walked by
 * VmTriggerAutoload in vm.c) */
typedef struct VmAutoloadCB VmAutoloadCB;
struct VmAutoloadCB
{
	ph7_value sCallback; /* Autoload callback (string or [obj,method] array) */
	ph7_value sInvoke;   /* Its registration-scope closure, or NULL (PH7_VmBindCallbackScope) */
	sxu8 bHole;          /* Unregistered: a php bucket left UNDEF (PH7_VmAutoloadNextPos) */
	sxu8 bTramp;         /* Resolved to __call/__callStatic where it was registered: never
	                      * the same record as the real method (VmAutoloadCanon) */
};
/* Shutdown-callback record (register_shutdown_function in vm_builtin_call.c;
 * invoked by VmInvokeShutdownCallbacks in vm.c) */
typedef struct VmShutdownCB VmShutdownCB;
struct VmShutdownCB
{
	ph7_value sCallback; /* Shutdown callback */
	ph7_value sInvoke;   /* Its registration-scope closure, or NULL (PH7_VmBindCallbackScope) */
	ph7_value *aArg;      /* Callback arguments: nArg values in a block of their own, so
	                       * they stay put when the queue grows under a running callback
	                       * (php has no limit on how many there are) */
	int nArg;             /* Total number of given arguments */
};
PH7_PRIVATE void PH7_VmShutdownCBRelease(ph7_vm *pVm,VmShutdownCB *pCB);
/* One register_tick_function() entry: a callback with its arguments, and php's
 * re-entry guard -- a tick inside the callback does not call it again. */
typedef struct VmTickCB VmTickCB;
struct VmTickCB
{
	VmShutdownCB sCB;
	sxu32 nId;      /* which registration this is: two of one callback are two entries */
	int bCalling;
};
PH7_PRIVATE sxi32 PH7_VmRunTicks(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmTicksRelease(ph7_vm *pVm);
/* Operand-stack guard slack (vm.c allocator; checked by the call machinery) */
#define VM_STACK_GUARD 16
/* Where php keeps its loadable extensions, upstream's default for this module API:
 * PHP_EXTENSION_DIR and the extension_dir directive both start here. */
#ifdef __WINNT__
#define PH7_EXTENSION_DIR "C:\\php\\ext"
#else
#define PH7_EXTENSION_DIR "/usr/local/lib/php/extensions/no-debug-non-zts-20250925"
#endif
/* vm.c closure/exception internals shared with vm_builtin_call.c */
PH7_PRIVATE int VmValueIsClosure(ph7_vm *pVm,ph7_value *pVal);
PH7_PRIVATE int PH7_VmFuncDisplayName(ph7_vm *pVm,ph7_vm_func *pFunc,const char **pzOut);
PH7_PRIVATE sxi32 VmClosureUnwrap(ph7_vm *pVm,ph7_value *pVal,ph7_value *pOut);
PH7_PRIVATE sxi32 VmThrowException(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE sxi32 VmThrowExceptionGive(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE void PH7_VmExceptionChainPrevious(ph7_class_instance *pThis,ph7_class_instance *pPrev);
PH7_PRIVATE ph7_class_instance * PH7_VmFrameDropLocals(ph7_vm *pVm,VmFrame *pFrame);
PH7_PRIVATE ph7_class_instance * PH7_VmFrameReleaseLocalObjects(ph7_vm *pVm,VmFrame *pFrame);
PH7_PRIVATE sxi32 VmReportUncaughtException(ph7_vm *pVm,const char *zClass,sxu32 nClass,const char *zMsg,sxu32 nMsg,const char *zFuncName,int nFuncLen);
PH7_PRIVATE ph7_value * VmNewOperandStack(ph7_vm *pVm,sxu32 nInstr);
/* Fiber/generator trampoline state (BYTECODE stages 2-4); shared between
 * vm.c's interpreter and vm_exec_ctx.c's park/resume machinery. */
/*
 * Boundary state of one VmByteCodeExec activation:
 * everything the executor must restore to continue an activation after a
 * nested call returns. pc/pTos are authoritative here only at activation
 * boundaries — the dispatch loop keeps them in locals for the hot path and
 * syncs around the call epilogue and the terminal labels. Stage 2 stacks
 * these records to replace the native recursion.
 */
typedef struct VmExecState VmExecState;
struct VmExecState
{
	VmInstr *aInstr;        /* Bytecode of this activation */
	ph7_value *pStack;      /* Operand-stack base (owned by this activation) */
	ph7_value *pTos;        /* Top-of-stack (synced at boundaries) */
	ph7_value *pHigh;       /* WATERMARK: the deepest pTos this activation ever reached,
	                         * sampled at each instruction fetch and synced with pTos at
	                         * the same boundaries. Nothing above it was ever written, so
	                         * it is what the operand stack's teardown sweep walks to --
	                         * see VmOperandStackRecycle. An OP_SPREAD that reallocs the
	                         * buffer resets it to the whole (grown) capacity rather than
	                         * carrying a pointer into the freed one. */
	sxu32 nStackCap;        /* pStack's allocated slot count; grows when an OP_SPREAD in
	                         * this activation reallocs the operand stack (see
	                         * VmGrowOperandStack). Saved/restored with the activation. */
	sxu32 nStackOrig;       /* The activation's ORIGINAL (ungrown) capacity — nMaxStack+guard,
	                         * fixed at entry. VmGrowOperandStack sizes headroom relative to
	                         * THIS (not the grown nStackCap) so capacity can't ratchet up
	                         * across statements that share one operand stack. */
	sxi32 pc;               /* Program counter (synced at boundaries) */
	sxu32 nExceptionBase;   /* Exception-stack depth at entry (finally-drain floor) */
	sxu32 nFinallyActBase;  /* aFinallyAction depth at entry: actions above it belong to
	                         * this activation and are DISCARDED (refs released) when the
	                         * activation ends — a `return` inside a redirect-entered
	                         * finally short-circuits OP_END_FINALLY, orphaning its
	                         * pending action (an FA_RETHROW holding the swallowed
	                         * exception), which would otherwise be mis-popped by an
	                         * enclosing function's next END_FINALLY. */
	VmFrame *pEntryFrame;   /* Active frame at entry (exec identity for VmRecordedResume) */
	ph7_value *pResult;     /* Where the terminal OP_DONE stores the result (or NULL) */
	sxu32 *pLastRef;        /* By-ref return out-param (or NULL) */
	ph7_vm_func *pEnforceRetFunc; /* Return-type enforcement target (user-fn bodies only) */
	sxu8 is_callback;       /* TRUE only for a C->PHP callback trampoline activation */
	sxu8 bReturnPropagates; /* TRUE only for a catch/finally mini-program */
	ph7_value *pHeldFrom;   /* While OP_CALL runs a builtin: the lowest operand slot that call
	                         * holds (its arguments and callee, up to pTos, both synced for
	                         * the call); 0 otherwise. What lies below it is the activation's
	                         * pending expression, which a throw the builtin (or a callback it
	                         * runs) raises abandons -- see VmReleaseAbandonedOperands. */
};
/*
 * One in-flight user-function call: what the caller's OP_CALL set up and the
 * pop boundary (VmCallFinish) must tear down.
 */
typedef struct VmCallRecord VmCallRecord;
struct VmCallRecord
{
	ph7_vm_func *pVmFunc;   /* Callee */
	VmFrame *pFrame;        /* Callee's VM frame (entered by the OP_CALL setup) */
	ph7_value *pFrameStack; /* Callee's operand stack (owned; freed here). NULL when the body was skipped */
	sxu32 nStackCap;        /* pFrameStack's allocated slot count — nMaxStack+VM_STACK_GUARD
	                         * at setup, updated if an OP_SPREAD in the callee grew it; the
	                         * pop-time recycle releases exactly this many slots */
	sxu32 nLiveTos;         /* How many of pFrameStack's slots this activation ever
	                         * touched: its operand-stack watermark + 1. The pop-time
	                         * recycle releases exactly this many and leaves the rest
	                         * alone -- see VmOperandStackRecycle */
	sxu32 nLastRef;         /* Callee body's last-referenced slot (by-ref return) */
	sxu8 bSelfPushed;       /* TRUE when the setup pushed onto pVm->aSelf */
};
/*
 * One node of the in-loop call-record stack (BYTECODE stage 2): the caller's
 * activation to restore plus the in-flight call to finish, linked to the
 * next-outer record. Nodes are pool-allocated individually so pointers into
 * them (sState.pLastRef aims at sCall.nLastRef while the callee runs) stay
 * stable — a growable array would invalidate them on realloc. The stack is a
 * LOCAL of each native VmByteCodeExec invocation: an inner native entry
 * (mini-program, C->PHP callback, ctx resume) can never unwind records that
 * belong to an outer invocation, preserving the old nesting isolation by
 * construction.
 */
typedef struct VmCallFrame VmCallFrame;
struct VmCallFrame
{
	VmExecState sCaller;   /* Caller activation, restored on pop */
	VmCallRecord sCall;    /* The in-flight call, finished (VmCallFinish) on pop */
	VmCallFrame *pPrev;    /* Next-outer record, or NULL at this invocation's base */
};
/*
 * One live dispatch invocation (VmByteCodeExec), linked innermost-first from
 * pVm->pExecLink. Its activations are the invocation's CURRENT one (*pState, synced
 * at boundaries -- around every out-of-line opcode handler) and the callers its
 * in-loop call records suspended (each record's sCaller, synced when the call was
 * pushed, with the call's own operands already popped). An in-place catch runs at
 * the throw site, deep inside all of them, and this is how it reaches the operand
 * stacks of the activations the throw is abandoning: php has freed what those
 * stacks hold before its handler runs (see VmReleaseAbandonedOperands). Both
 * pointers are 0 until the invocation's body fills them in.
 */
typedef struct VmExecLink VmExecLink;
struct VmExecLink
{
	VmExecState *pState;      /* the invocation's current activation */
	VmCallFrame **ppCallTop;  /* its in-loop call-record stack (innermost first) */
	VmExecLink *pPrev;        /* next-outer invocation, or NULL */
};
typedef struct VmParkedSegment VmParkedSegment;
/*
 * BYTECODE stage 4: a Fiber::suspend() from inside a nested PHP call parks the
 * whole trampoline record segment here instead of unwinding it. The records,
 * their VmFrames and operand stacks all stay alive on the heap (that IS what a
 * suspended fiber is); only the dispatch loop's pointers move into the ctx.
 * Resume re-pushes the chain and continues INSIDE the innermost callee.
 */
struct VmParkedSegment
{
	VmExecState sState;    /* Innermost activation — resume re-enters here (pTos synced) */
	VmCallFrame *pCallTop; /* Parked record chain (caller activations toward the body) */
	VmFrame *pTopFrame;    /* pVm->pFrame at suspend (innermost callee / open-try frame) */
	sxu32 nOldExcBase;     /* pCtx->nExceptionBase at park — resume rebases the segment's
	                        * absolute nExceptionBase floors by (newBase - nOldExcBase) */
	sxu32 nOldFinBase;     /* pCtx->nFinallyBase at park — resume rebases the segment's
	                        * absolute nFinallyActBase floors by its OWN delta (the two
	                        * stacks move independently) */
	int nRecords;          /* Chain length: each record contributed one nRecursionDepth++
	                        * (and, if bSelfPushed, one aSelf push) that VmCallFinish never
	                        * ran. Deactivate that accounting while parked, reactivate on
	                        * resume; an abandoned segment stays deactivated. */
};

PH7_PRIVATE sxi32 VmByteCodeExec(ph7_vm *pVm,VmInstr *aInstr,ph7_value *pStack,int nTos,
	ph7_value *pResult,sxu32 *pLastRef,int is_callback,sxi32 nPc,
	ph7_vm_func *pEnforceRetFunc,int bReturnPropagates,
	VmParkedSegment *pAdoptSegment,ph7_value **ppBaseOwner,
	sxu32 *pnBaseCap,sxu32 nStackOrig);
/* vm.c frame/type-enforcement internals shared with vm_exec_ctx.c (and the
 * upcoming vm_error.c) */
PH7_PRIVATE int VmCheckPseudoType(ph7_vm *pVm, ph7_value *pValue, const SyString *pClass);
PH7_PRIVATE sxi32 VmCoerceToUnion(ph7_vm *pVm, ph7_value *pValue, SySet *pAlts, int bNullable, int bStrict,
	ph7_class *pSelf);
PH7_PRIVATE void VmMaterializeIntTyped(ph7_value *pVal, sxu32 nType);
PH7_PRIVATE void VmDropResumeTarget(ph7_vm *pVm, VmFrame *pFrame);
PH7_PRIVATE void VmReleaseFrameForeachSteps(ph7_vm *pVm, VmFrame *pFrame);
PH7_PRIVATE void VmReleaseFrameForeachStepsTo(ph7_vm *pVm,VmFrame *pFrame,ph7_foreach_step *pKeep);
PH7_PRIVATE void VmReleaseFrameSuspendedGenSteps(ph7_vm *pVm, VmFrame *pFrame);
/* The in-place-catch resume record, moved as a whole. See its four fields in ph7_vm. */
typedef struct VmResumeTarget {
	VmFrame *pFrame;
	sxu32 iPc;
	void *pInstr;
	sxi32 iStackDepth;
} VmResumeTarget;
PH7_PRIVATE void VmSetResumeTarget(ph7_vm *pVm,VmFrame *pFrame,sxu32 iPc,void *pInstr,sxi32 iStackDepth);
PH7_PRIVATE void VmClearResumeTarget(ph7_vm *pVm);
PH7_PRIVATE void VmSaveResumeTarget(ph7_vm *pVm,VmResumeTarget *pSave);
PH7_PRIVATE void VmRestoreResumeTarget(ph7_vm *pVm,const VmResumeTarget *pSave);
/* Flags for VmEnforcePropertyTypeOnStore(). CLONE_INIT is php 8.5's
 * clone-with re-initialization of a readonly property; VIA_REF says the write
 * arrived through a REFERENCE to the slot rather than through the property
 * itself, which is a sentence of its own in php. */
#define VM_TYPED_STORE_CLONE_INIT 0x01
#define VM_TYPED_STORE_VIA_REF    0x02
#define VM_TYPED_STORE_MAGIC_GET  0x04 /* not a store: __get's answer for an unset typed
                                        * property, held to the type alone */
PH7_PRIVATE sxi32 VmEnforcePropertyTypeOnStore(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue,int iStoreFlags);
PH7_PRIVATE sxi32 PH7_VmNativeSetSlot(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue);
PH7_PRIVATE sxi32 PH7_VmStoreFilterRegister(ph7_vm *pVm,VmClassAttr *pVmAttr);
PH7_PRIVATE void PH7_VmStoreFilterDrop(ph7_vm *pVm,ph7_class_attr *pAttr,sxu32 nIdx);
PH7_PRIVATE sxi32 VmEnforceScalarType(ph7_value *pVal, sxu32 nType, int bStrict);
PH7_PRIVATE void VmExcReleaseAll(ph7_vm *pVm,SySet *pSet);
PH7_PRIVATE const char *VmFormatValueClassName(ph7_value *pValue,char *zBuf,sxu32 nBuf);
PH7_PRIVATE int VmFuncHasReturnType(ph7_vm_func *pFunc);
PH7_PRIVATE int PH7_VmHookSplitName(SyString *pName,SyString *pProp,const char **pzKind);
PH7_PRIVATE int PH7_VmHookFuncName(ph7_class *pClass,ph7_vm_func *pFunc,SyBlob *pOut);
PH7_PRIVATE sxu32 VmFuncRequiredArgCount(ph7_vm_func *pFunc,sxu32 *pnNonVariadic);
PH7_PRIVATE void VmLeaveFrame(ph7_vm *pVm);
PH7_PRIVATE void VmFuncCvOrder(ph7_vm *pVm,ph7_vm_func *pFunc);
PH7_PRIVATE int PH7_ClassEngineConstantValue(ph7_vm *pVm,VmInstr *pIn,ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_ClassConstTypeCheck(ph7_gen_state *pGen,ph7_class *pSub,ph7_class *pOwner,
	ph7_class_attr *pParent,ph7_class_attr *pChild);
PH7_PRIVATE int PH7_ClassHookParamCheck(ph7_gen_state *pGen,ph7_class *pClass,ph7_class_attr *pAttr,
	ph7_class_method *pMeth);
PH7_PRIVATE void PH7_GenNoteCvName(ph7_gen_state *pGen,const SyToken *pName);
PH7_PRIVATE const char * PH7_GenInternVarName(ph7_gen_state *pGen,const SyString *pName);
PH7_PRIVATE sxu32 PH7_GenCvMark(ph7_gen_state *pGen);
PH7_PRIVATE void PH7_GenCvDefer(ph7_gen_state *pGen,sxu32 nFrom,sxu32 nTo,sxu32 nLine);
PH7_PRIVATE void VmOrderFrameLocals(ph7_vm *pVm,VmFrame *pFrame);
PH7_PRIVATE int VmNativeNestingExceeded(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmCStackExhausted(ph7_vm *pVm,sxu32 nSlack);
#define PH7_WALK_STACK_SLACK (64u << 10) /* a value walker's head start on the VM-entry guard */
PH7_PRIVATE sxi32 PH7_VmThrowStackSizeError(ph7_vm *pVm);
PH7_PRIVATE sxi32 VmNativeNestingFatal(ph7_vm *pVm);
PH7_PRIVATE VmFrame * VmNewFrame(ph7_vm *pVm, void *pUserData, ph7_class_instance *pThis);
PH7_PRIVATE ph7_class *VmHintScopeClass(ph7_vm *pVm, ph7_class *pDecl, ph7_class *pUsing);
PH7_PRIVATE int VmClassHintMatches(ph7_vm *pVm,const SyString *pName,ph7_class *pScope,
	ph7_value *pVal,ph7_class **ppResolved);
PH7_PRIVATE const char *VmHintTextResolved(ph7_vm *pVm,const SyString *pDeclared,ph7_class *pScope,
	char *zBuf,sxu32 nBuf);
#define PH7_HINT_TEXT_ITERABLE 0x1 /* expand a standalone `iterable` to Traversable|array */
#define PH7_HINT_TEXT_STATIC   0x2 /* resolve `static` beside `self`/`parent` */
#define PH7_HINT_TEXT_ANON     0x4 /* name an anonymous class too (its display name) */
PH7_PRIVATE const char *VmHintTextResolvedEx(ph7_vm *pVm,const SyString *pDeclared,ph7_class *pScope,
	int iFlags,char *zBuf,sxu32 nBuf);
PH7_PRIVATE ph7_class *VmHintScopeDeclared(ph7_class *pDecl);
PH7_PRIVATE int PH7_ClassHookParamAccepts(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,
	ph7_vm_func_arg *pArg);
PH7_PRIVATE ph7_class *VmResolveTypeClass(ph7_vm *pVm, const SyString *pCN, ph7_class *pSelf);
PH7_PRIVATE const char *VmScalarTypeName(sxu32 nType, SyString *pDeclared, char *zBuf, sxu32 nBuf);
PH7_PRIVATE const char *VmClassHintTypeName(const SyString *pAsWritten,ph7_class *pResolved,
	int bNullable,char *zBuf,sxu32 nBuf);
PH7_PRIVATE sxi32 VmThrowBuiltinTooFewArgs(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName, sxu32 nPassed,sxu32 nRequired,sxu32 nMaxDeclared);
PH7_PRIVATE sxi32 VmThrowBuiltinTooManyArgs(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName, sxu32 nPassed,sxu32 nMax,sxu32 nRequired);
PH7_PRIVATE sxi32 VmThrowBuiltinExtraNamed(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName);
PH7_PRIVATE sxi32 VmThrowTooFewArgs(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName, ph7_vm_func *pCallee,sxu32 nPassed,sxu32 nRequired,sxu32 nNonVariadic,int bCallSite);
PH7_PRIVATE void PH7_VmWarnByRefValueGiven(ph7_vm *pVm,ph7_class *pOwnerClass,ph7_vm_func *pCallee,sxu32 nArgPos,SyString *pArgName);
PH7_PRIVATE sxi32 VmThrowByRefRefusal(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName,ph7_vm_func *pCallee,sxu32 nArgPos,SyString *pArgName);
PH7_PRIVATE sxi32 VmThrowTypeErrorForArg(ph7_vm *pVm,ph7_class *pOwnerClass,ph7_vm_func *pCallee,sxu32 nArg,SyString *pArgName,const char *zExpected,const char *zGiven);
PH7_PRIVATE sxi32 VmVariadicElementTypeCheck(ph7_vm *pVm,ph7_class *pSelfHint,ph7_vm_func *pCallee,ph7_vm_func_arg *pFormal,ph7_value *pVal,sxu32 nArgPos,int bCallIsStrict);
PH7_PRIVATE ph7_value * VmReserveMemObj(ph7_vm *pVm,sxu32 *pIndex);
PH7_PRIVATE sxi32 VmMemPoolInit(VmMemPool *pPool,SyMemBackend *pAllocator);
PH7_PRIVATE ph7_value * VmMemPoolReserve(VmMemPool *pPool,sxu32 *pIndex);
PH7_PRIVATE ph7_value * PH7_ReserveMemObjIdx(ph7_vm *pVm,sxu32 *pIndex);
PH7_PRIVATE sxi32 VmMemPoolTruncate(VmMemPool *pPool,sxu32 nNewSize);
PH7_PRIVATE void VmMemPoolFreeSlot(VmMemPool *pPool,sxu32 nIdx);
/* Argument-unpacking key capture (PHP 8.1 named-parameter semantics for spreads).
 * `pMap->aNames` is COMPILE-TIME metadata indexed by compile-time argument
 * position, but a runtime spread expands its slot to a variable element count,
 * so any spread that expands to !=1 element shifts the following actual stack
 * positions out of alignment with aNames — and the element keys (which PHP 8.1
 * treats as named arguments) are otherwise discarded. OP_SPREAD records one
 * VmSpreadRun per expansion plus one VmSpreadKey per element (in order) on the
 * VM; CALL/NEW replay them (VmBuildEffectiveArgMap) into an effective map with
 * one name entry per ACTUAL slot, then let the existing named-argument resolver
 * run unchanged. The same runs give each call its own argument-count growth
 * (VmSpreadOwnExtra). This call's runs are consumed (truncated) at the CALL. */
typedef struct VmSpreadRun VmSpreadRun;
struct VmSpreadRun {
	ph7_value *pStart;   /* First stack slot the expansion wrote (the source slot) */
	sxu32 nCount;        /* Elements produced (0 for an empty array) */
	sxu32 nKeyStart;     /* aSpreadKey index of this run's first element key */
	sxu32 nBlobStart;    /* sSpreadKeyBlob length before this run's keys were appended */
};
typedef struct VmSpreadKey VmSpreadKey;
struct VmSpreadKey {
	sxu32 nOff;          /* Byte offset into pVm->sSpreadKeyBlob (valid iff nLen>0) */
	sxu32 nLen;          /* Key length; 0 == integer key == positional element */
};
#define VM_STACK_UNMODELED SXU32_HIGH /* shared by vm.c (stack modeling) and vm_exec.c */
/* vm_ops_*.c — opcode handlers extracted from VmByteCodeExecBody. The loop
 * syncs pTos/pc into its VmExecState, calls the handler, reloads them and
 * maps the returned code onto its labels. */
typedef enum VmOpRc {
	VM_OP_NEXT = 0,   /* arm done: fall to the loop's trailing pc++ */
	VM_OP_ABORT,      /* -> the loop's Abort label */
	VM_OP_EXCEPTION   /* -> the loop's Exception label */
} VmOpRc;
PH7_PRIVATE int VmRecordedResume(ph7_vm *pVm,sxi32 *pResumePc,VmFrame *pEntryFrame,VmInstr *aInstr);
/*
 * Does the pending ROOT C inline redirect belong to the activation running
 * (aInstrArg, pEntryArg)? Both halves are needed: the bytecode array alone is
 * shared by every live activation of one function (see pInlineFrame). A redirect
 * whose owning frame was invalidated (VmDrainFinally retires a handler by zeroing
 * it) names no activation, so it falls back to the bytecode array alone — losing
 * the catch entirely would be worse than landing it one activation over.
 */
#define VmInlineOwnedBy(pVm,aInstrArg,pEntryArg) \
	((pVm)->pInlineInstr == (void *)(aInstrArg) \
	 && ((pVm)->pInlineFrame == 0 || (pVm)->pInlineFrame == (void *)(pEntryArg)))
PH7_PRIVATE void VmPopOperand(ph7_value **ppTos, sxi32 nPop);
PH7_PRIVATE void VmForeachStepUnlink(ph7_foreach_info *pInfo,ph7_foreach_step *pStep);
PH7_PRIVATE int VmHookGuardHeld(ph7_vm *pVm,void *pThis,ph7_class_attr *pAttr);
PH7_PRIVATE void VmForeachHashmapStepRelease(ph7_vm *pVm,ph7_foreach_info *pInfo,ph7_foreach_step *pStep,int bPop);
PH7_PRIVATE void VmForeachStepRelease(ph7_vm *pVm,ph7_foreach_info *pInfo,ph7_foreach_step *pStep);
PH7_PRIVATE void VmForeachStepAbandon(ph7_vm *pVm,ph7_foreach_info *pInfo,ph7_foreach_step *pStep,ph7_class_instance *pThis);
PH7_PRIVATE int VmClassAllowsDynamicProps(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE int VmClassHasAttributeNamed(ph7_class *pClass,const char *zName,sxu32 nName);
/* __PHP_Incomplete_Class: unserialize()'s carrier object (vm.c helpers).
 * PH7_INCOMPLETE_MAGIC_MEMBER is php's MAGIC_MEMBER — the dynamic property that
 * remembers the original class name; the serializer strips it back out. */
#define PH7_INCOMPLETE_MAGIC_MEMBER "__PHP_Incomplete_Class_Name"
PH7_PRIVATE int PH7_VmIsIncompleteClass(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE void PH7_VmIncompleteMsg(ph7_vm *pVm,ph7_class_instance *pThis,const char *zWhat,SyBlob *pOut);
PH7_PRIVATE void PH7_VmIncompleteAccessWarn(ph7_vm *pVm,ph7_class_instance *pThis,SyString *pFuncName);
PH7_PRIVATE void VmRecreateDeclaredAttr(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_attr *pAttr,VmClassAttr **ppAttr);
PH7_PRIVATE int VmMemberCtxIsLookup(sxi32 iP2);
PH7_PRIVATE int VmMemberCtxWantsValue(sxi32 iP2);
PH7_PRIVATE int VmMemberNextIsWrite(const VmInstr *pNext);
PH7_PRIVATE int VmMemberNextIsRmw(const VmInstr *pNext);
PH7_PRIVATE int VmNextIsCompoundAssign(const VmInstr *pNext);
PH7_PRIVATE sxi32 VmSpreadOwnExtra(ph7_vm *pVm, sxi32 iP1, ph7_value *pTos);
PH7_PRIVATE VmCallArgMap *VmEffCallArgMap(ph7_vm *pVm, VmInstr *pInstr, ph7_value *pArg, sxu32 nActual, VmCallArgMap *pStorage);
PH7_PRIVATE int VmMagicGuardHeld(ph7_vm *pVm,void *pThis,const SyString *pName,sxu8 cKind);
PH7_PRIVATE void VmMagicGuardPush(ph7_vm *pVm,void *pThis,const SyString *pName,sxu8 cKind);
PH7_PRIVATE void VmMagicGuardPop(ph7_vm *pVm);
PH7_PRIVATE void VmPinMemObjSlot(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void PH7_VmBindAttrRef(ph7_vm *pVm,VmClassAttr *pVmAttr,sxu32 nSrcIdx);
PH7_PRIVATE void VmPinMemObjSlotCounted(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void VmFrameReleaseForeignSlot(ph7_vm *pVm,struct VmFrame *pFrame,sxu32 nIdx);
PH7_PRIVATE void VmUnpinMemObjSlot(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxi32 PH7_VmUnbindAttrRef(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pValue);
PH7_PRIVATE void PH7_VmSlotReadopt(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxi32 VmSpreadMergeStep(ph7_vm *pVm, ph7_value *pKey, ph7_value *pValue, void *pUserData);
PH7_PRIVATE int VmValueIsTraversable(ph7_vm *pVm, ph7_value *pVal);
PH7_PRIVATE sxi32 VmHashmapRefInsert(ph7_hashmap *pMap, const char *zKey, sxu32 nByte, sxu32 nRefIdx);
PH7_PRIVATE void VmWarnCannotUseAsArray(ph7_vm *pVm,sxi32 iFlags);
PH7_PRIVATE sxi32 VmHookRmwConsume(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void VmHookRmwFreeScratch(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxi32 VmHookSetDispatch(ph7_vm *pVm,ph7_class_instance *pHThis,ph7_class_attr *pHAttr,ph7_value *pValue);
PH7_PRIVATE sxi32 VmHookSetForCloneWith(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_attr *pAttr,ph7_value *pValue);
PH7_PRIVATE void VmMagicSetDispatch(ph7_vm *pVm,ph7_class_instance *pSetThis,const SyString *pName,ph7_value *pValue);
PH7_PRIVATE ph7_exception * VmExcActivate(ph7_vm *pVm,ph7_exception *pCompiled);
PH7_PRIVATE ph7_exception * VmExcLive(ph7_vm *pVm,ph7_exception *pCompiled);
PH7_PRIVATE sxi32 VmIsUnorderedCmp(ph7_value *pLeft,ph7_value *pRight);
PH7_PRIVATE sxu32 VmComputeMaxStack(ph7_vm *pVm, VmInstr *aInstr, sxu32 nInstr);
PH7_PRIVATE sxi32 VmDrainFinally(ph7_vm *pVm, sxu32 nExceptionBase);
PH7_PRIVATE sxi32 VmFrameLink(ph7_vm *pVm,SyString *pName);
PH7_PRIVATE void VmHookRmwDropTop(ph7_vm *pVm);
PH7_PRIVATE sxi32 VmInitCallContext(ph7_context *pOut, ph7_vm *pVm, ph7_user_func *pFunc, ph7_value *pRet, sxi32 iFlags);
PH7_PRIVATE void VmMaterializeCatchReturn(ph7_vm *pVm, ph7_value *pResult, VmFrame *pEntryFrame);
PH7_PRIVATE ph7_value * VmOperandStackAlloc(ph7_vm *pVm, sxu32 nSlots);
PH7_PRIVATE void VmOperandStackRecycle(ph7_vm *pVm, ph7_value *pStack, sxu32 nCap, sxu32 nLive);
PH7_PRIVATE ph7_vm_func * VmOverload(ph7_vm *pVm, ph7_vm_func *pList, ph7_value *aArg, int nArg);
PH7_PRIVATE void VmReleaseCallContext(ph7_context *pCtx);
PH7_PRIVATE void PH7_VmFrameFreeDupNames(ph7_vm *pVm,VmFrame *pFrame);
PH7_PRIVATE sxi32 VmResolveNamedArgs(ph7_vm *pVm, VmCallArgMap *pMap, ph7_vm_func_arg *aFormalArg, sxu32 nNonVariadic, sxi32 iVariadicIdx, sxu32 nActual, sxi32 *aSlot, sxu8 *aUsed);
PH7_PRIVATE void VmSpreadExpandMap(ph7_vm *pVm, ph7_value **ppTos, ph7_hashmap *pMap, int bVarSource);
PH7_PRIVATE sxi32 VmSpreadValuesStep(ph7_vm *pVm, ph7_value *pKey, ph7_value *pValue, void *pUserData);
PH7_PRIVATE int VmStringWantsPerlIncr(ph7_value *pVal);
PH7_PRIVATE sxi32 VmSuspendCtx(ph7_vm *pVm, ph7_exec_ctx *pCtx, sxi32 pc, sxi32 nTos);
PH7_PRIVATE int VmExcMatches(ph7_exception *pExc,ph7_exception *pCompiled);
PH7_PRIVATE void VmSpreadConsume(ph7_vm *pVm);
PH7_PRIVATE VmOpRc VmExecOpSwitch(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpCatch(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpLoadException(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpSpaceship(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpGe(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpLe(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpTne(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpTeq(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpNeq(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpLor(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpShrStore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpShr(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpMulStore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpLoadList(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpUnsetVar(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpConsume(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpMatch(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpStatic(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpClone(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpThrow(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpNullcStore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpDiv(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpModStore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpMod(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpSubStore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpSub(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpPowStore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE void PH7_MemObjPow(ph7_value *pBase,ph7_value *pExp,ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_VmArrayLiteralKey(ph7_vm *pVm,ph7_value *pKey);
PH7_PRIVATE VmOpRc VmExecOpLoadMap(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpLoadIdx(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpLoadClosure(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpStoreIdxRef(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpStoreRef(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpMember(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpNew(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpForeachInit(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpForeachStep(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
PH7_PRIVATE VmOpRc VmExecOpForeachFree(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
/* vm_error.c — error/diagnostics/type-enforcement machinery shared with vm.c */
PH7_PRIVATE sxi32 PH7_VmErrPhpBit(sxi32 iErr);
PH7_PRIVATE void VmGetFrameContext(ph7_vm *pVm,const char **pzFuncName,int *pnFuncLen);
PH7_PRIVATE void PH7_VmActiveFuncName(ph7_vm *pVm,SyBlob *pOut);
PH7_PRIVATE sxi32 VmEnterFrame(ph7_vm *pVm,void *pUserData,ph7_class_instance *pThis,VmFrame **ppFrame);
PH7_PRIVATE void VmExcRelease(ph7_vm *pVm,ph7_exception *pExc);
PH7_PRIVATE void VmClearFramePending(VmFrame *pFrame);
PH7_PRIVATE sxi32 VmDrainCrossedTrys(ph7_vm *pVm,sxu32 nCross,sxu32 nFloor);
PH7_PRIVATE int VmConstExprSitePush(ph7_vm *pVm,SySet *pByteCode,int bAlways);
PH7_PRIVATE sxi32 VmLocalExecIntoObj(ph7_vm *pVm,SySet *pByteCode,ph7_value **ppMemObj,int bReturnPropagates);

PH7_PRIVATE sxi32 VmArithOperandCheck(ph7_vm *pVm,ph7_value *pLeft,ph7_value *pRight,const char *zOp,SyBlob *pMsgOut);
PH7_PRIVATE const char * VmArithTypeName(ph7_value *pVal);
PH7_PRIVATE const char * VmArithValueName(ph7_value *pVal);
PH7_PRIVATE void VmIncDecTypeErrorMsg(ph7_value *pVal,int bIncr,SyBlob *pMsgOut);
PH7_PRIVATE sxi32 VmUnaryArithOperandCheck(ph7_vm *pVm,ph7_value *pVal,SyBlob *pMsgOut);
PH7_PRIVATE void VmBitNotTypeErrorMsg(ph7_value *pVal,SyBlob *pMsgOut);
PH7_PRIVATE void VmStringBitwise(ph7_value *pLeft,ph7_value *pRight,int cOp,SyBlob *pOut);
PH7_PRIVATE sxi32 VmCheckReadonlyMutate(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxi32 VmCheckSetVisibility(ph7_vm *pVm,ph7_class *pOwner,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 VmThrowNativeNoWrite(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 VmThrowNativeNoUnset(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 VmThrowNativeReadOnly(ph7_vm *pVm,ph7_class_attr *pAttr);
PH7_PRIVATE void PH7_NativeMarkAttrReadOnly(ph7_class_instance *pThis,const char *zProp);
PH7_PRIVATE sxi32 VmCheckReadonlyUnset(ph7_vm *pVm,ph7_class *pClass,VmClassAttr *pVmAttr);
PH7_PRIVATE sxi32 PH7_VmCheckIndirectModify(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmSlotIsUninitProperty(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE sxi32 PH7_VmCheckIndirectModifyAttr(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 VmCloneApplyUpdate(ph7_vm *pVm,ph7_class_instance *pClone, const char *zName,sxu32 nName,ph7_value *pValue);
PH7_PRIVATE void VmCoalesceDisarm(ph7_vm *pVm);
PH7_PRIVATE sxi32 VmConstCycleThrow(ph7_vm *pVm);
PH7_PRIVATE ph7_class * VmCurrentSelf(ph7_vm *pVm);
PH7_PRIVATE sxi32 VmEnforceConstantType(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue,int bLazy);
PH7_PRIVATE sxi32 VmEnforceTypedDefault(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue);
PH7_PRIVATE ph7_value * PH7_VmDefCacheGet(ph7_vm *pVm,ph7_class *pClass,sxu32 nPos);
PH7_PRIVATE void PH7_VmDefCachePut(ph7_vm *pVm,ph7_class *pClass,sxu32 nPos,ph7_value *pVal);
PH7_PRIVATE ph7_value * PH7_VmResolvedDefaultCached(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 VmCheckTypedDefault(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue);
PH7_PRIVATE int VmTypedDefaultRefusal(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue,SyBlob *pMsg);
PH7_PRIVATE int VmConstantTypeRefusal(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue,SyBlob *pMsg);
PH7_PRIVATE int VmArgDefaultRefusal(ph7_vm *pVm,ph7_class *pScope,ph7_vm_func_arg *pArg,ph7_value *pValue,SyBlob *pMsg);
PH7_PRIVATE int VmArgDefaultWidens(ph7_vm_func_arg *pArg,ph7_value *pValue);
PH7_PRIVATE sxi32 VmEnforceArgType(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_vm_func_arg *pFormal,
	sxu32 nArgPos,ph7_value *pVal,int bStrict,ph7_class *pSelfHint);
PH7_PRIVATE int VmClassStaticDeferPending(ph7_class *pClass);
PH7_PRIVATE int PH7_VmClassResolving(ph7_class *pClass);
PH7_PRIVATE sxi32 PH7_VmMaterializeClassStatics(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE void PH7_VmResolvedDefault(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue);
PH7_PRIVATE sxi32 VmEnforceReturnType(ph7_vm *pVm, ph7_vm_func *pFunc, ph7_value *pValue);
PH7_PRIVATE sxi32 VmEnumMaterializeCase(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pCase);
PH7_PRIVATE int VmFinallyAdvance(ph7_vm *pVm, VmInstr *aInstr, int *pnCross, sxu32 *pPc);
PH7_PRIVATE int VmRecursionExceeded(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmFatalHalt(ph7_vm *pVm);
PH7_PRIVATE int PH7_VmObIsShutdownCaller(const SyString *pName);
PH7_PRIVATE sxi32 VmRecursionFatal(ph7_vm *pVm);
PH7_PRIVATE int VmValueIsLossyToInt(ph7_value *pVal);
PH7_PRIVATE int PH7_VmExitStatusOf(ph7_value *pVal,sxi32 *piStatus);
PH7_PRIVATE sxi32 VmRejectFloatOperand(ph7_vm *pVm,ph7_value *pVal);
PH7_PRIVATE sxi32 VmThrowArgNotPassed(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName, ph7_vm_func *pCallee,sxu32 nArg,SyString *pArgName);
PH7_PRIVATE sxi32 VmThrowBuiltinError(ph7_vm *pVm,const char *zClass,sxu32 nClass,SyBlob *pMsg);
PH7_PRIVATE sxi32 PH7_VmThrowCallSiteError(ph7_vm *pVm,ph7_vm_func *pCallee,SyBlob *pMsg);
PH7_PRIVATE sxi32 PH7_VmTempDimByRef(ph7_vm *pVm,ph7_vm_func *pCallee,VmCallArgMap *pMap,sxu32 nPos);
PH7_PRIVATE sxi32 VmThrowBuiltinErrorCode(ph7_vm *pVm,const char *zClass,sxu32 nClass,
	SyBlob *pMsg,sxi32 iCode);
PH7_PRIVATE sxi32 VmThrowFixedError(ph7_vm *pVm, const char *zClass, const char *zMsg);
PH7_PRIVATE sxi32 VmThrowFixedErrorCode(ph7_vm *pVm,const char *zClass,sxi32 iCode,
	const char *zMsg);
PH7_PRIVATE sxi32 VmThrowFromVm(ph7_vm *pVm, const char *zClass, const char *zMsg, sxu32 nMsg);
PH7_PRIVATE sxi32 PH7_VmThrowFromVmPrev(ph7_vm *pVm,const char *zClass,const char *zMsg,sxu32 nMsg,
	ph7_class_instance *pPrev);
PH7_PRIVATE sxi32 VmThrowNamedArgError(ph7_vm *pVm,const char *zMsg,sxu32 nMsg);
PH7_PRIVATE sxi32 VmThrowSpreadError(ph7_vm *pVm,ph7_value *pBad,int bArgUnpack);
PH7_PRIVATE sxi32 VmThrowUninitializedPropertyError(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 VmThrowAutoInitArrayError(ph7_vm *pVm,VmClassAttr *pVmAttr);
PH7_PRIVATE sxi32 VmAutoInitArrayProperty(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pSlot);
PH7_PRIVATE sxi32 VmRefUninitTypedProperty(ph7_vm *pVm,ph7_class *pClass,VmClassAttr *pVmAttr,ph7_value *pSlot);
PH7_PRIVATE sxi32 VmUncaughtException(ph7_vm *pVm, ph7_class_instance *pThis);
/* vm_arg_check.c — builtin arity/signature enforcement, called from vm.c */
PH7_PRIVATE void VmSetBuiltinArity(ph7_vm *pVm);
PH7_PRIVATE void VmSetBuiltinSignatures(ph7_vm *pVm);
/* Signature-string derivations, shared with the native-class builder: one
 * PHP-style parameter list ("string $s, int $o = 0") is the single source of a
 * callee's arity bounds and by-ref positions, for a builtin and a native method
 * alike — which is how a native method gets the too-few/too-many ArgumentCountError
 * that a prelude-declared method never had. */
PH7_PRIVATE void VmDeriveArityFromSig(const char *zSig,sxi16 *pnMin,sxu8 *pbAtLeast,sxi16 *pnMax,sxu8 *pbHasMax);
PH7_PRIVATE sxu32 VmDeriveByRefMaskFromSig(const char *zSig);
PH7_PRIVATE int VmBuiltinPrefersRef(SyString *pName);
PH7_PRIVATE sxi32 PH7_VmBindNamedArgsToSig(ph7_context *pCtx,ph7_user_func *pFunc,VmCallArgMap *pMap,SySet *pArgSet,int *pnArg,int *pnExtra,VmCallArgMap *pTail);
/* PH7_VmBuiltinExtraNamedRule: what a variadic builtin does with unknown named extras */
#define VM_XNAMED_TAKE          0
#define VM_XNAMED_REFUSE        1
#define VM_XNAMED_BEFORE_TYPES  2
#define VM_XNAMED_BEFORE_ARITY  3
PH7_PRIVATE int PH7_VmBuiltinExtraNamedRule(const SyString *pName);
PH7_PRIVATE sxi32 PH7_VmRefuseExtraNamed(ph7_context *pCtx,ph7_user_func *pFunc);
PH7_PRIVATE sxi32 VmEnforceBuiltinArgTypes(ph7_context *pCtx,ph7_user_func *pFunc,int nGiven,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_VmScreenByRefArgShapes(ph7_context *pCtx,ph7_user_func *pFunc,VmCallArgMap *pMap,int nGiven,ph7_value **apArg);
PH7_PRIVATE int PH7_VmSigParamName(const char *zSig,int nPos,SyString *pOut);
PH7_PRIVATE int PH7_VmSigNamedParam(const char *zSig,const SyString *pName,int *pbVariadic);
PH7_PRIVATE int PH7_VmSigDefaultToValue(ph7_context *pCtx,const char *z,int n,ph7_value *pOut); /* vm_builtin_reflection.c */
PH7_PRIVATE int PH7_VmArgRefusedByRef(VmCallArgMap *pMap,sxu32 nPos,ph7_value *pVal);
PH7_PRIVATE sxi32 PH7_VmResolveDeferredArgs(ph7_vm *pVm,ph7_value *pArg,ph7_value *pTos,
	ph7_vm_func_arg *pFormal,sxu32 nFormal,sxu32 nByRefMask,int bAllByRef,int bAllByValue,
	VmCallArgMap *pCallMap);
PH7_PRIVATE void PH7_VmArgTempCallNotice(ph7_vm *pVm,VmCallArgMap *pMap,sxu32 nPos,ph7_value *pVal);
PH7_PRIVATE int PH7_ArgSatisfiesString(ph7_value *pArg);
PH7_PRIVATE int PH7_ArgSatisfiesStringIn(ph7_context *pCtx,ph7_value *pArg);
PH7_PRIVATE int PH7_ArgIsUnstringableObject(ph7_value *pArg);
PH7_PRIVATE void VmDeprecatedAttrNotice(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass);
PH7_PRIVATE void VmDeprecatedAttrNoticeAs(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass,
	const SyString *pCalled);
PH7_PRIVATE void PH7_MarkDeprecatedFunctions(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmDeprecatedCallNotice(ph7_vm *pVm,const ph7_deprecated_name *pDep);
/* vm_exec_ctx.c — Fiber/Generator/Closure engine shared with vm.c */
PH7_PRIVATE sxi32 PH7_VmInstallClosureNative(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInstallFiberNative(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInstallGeneratorNative(ph7_vm *pVm);
PH7_PRIVATE void VmStampCoroutineCallSite(ph7_vm *pVm, ph7_exec_ctx *pCtx);
PH7_PRIVATE int vm_builtin_Closure_bindTo(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Closure_call(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Closure_construct(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Closure_invoke(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE ph7_hashmap_node * PH7_WeakMapValueNode(ph7_vm *pVm,ph7_class_instance *pMap,
	ph7_class_instance *pKey,ph7_hashmap **ppVals);
PH7_PRIVATE int vm_builtin_Closure_fromCallable(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Closure_getCurrent(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_construct(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_destruct(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_getReturn(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_isRunning(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_isStarted(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_isSuspended(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_isTerminated(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_getCurrent(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_resume(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_start(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_throw(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Fiber_suspend(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_current(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_destruct(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_debugInfo(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_getReturn(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_key(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_next(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_rewind(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_send(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_throw(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE int vm_builtin_Generator_valid(ph7_context *pCtx, int nArg, ph7_value **apArg);
PH7_PRIVATE ph7_class_instance * VmCreateClosure(ph7_vm *pVm, const SyString *pName, ph7_class_instance *pBoundThis, const SyString *pScope);
PH7_PRIVATE ph7_class * VmFccResolveScope(ph7_vm *pVm, ph7_value *pTarget);
PH7_PRIVATE ph7_class * PH7_VmResolveScopeName(ph7_vm *pVm, const char *zCls, sxu32 nCls);
PH7_PRIVATE int PH7_VmIsScopeKeyword(const char *zName,sxu32 nName);
PH7_PRIVATE ph7_class * PH7_VmResolveCallableScope(ph7_vm *pVm,const char *zCls,sxu32 nCls);
PH7_PRIVATE ph7_class_instance * VmFccWrapValue(ph7_vm *pVm, ph7_value *pValue, int bBindCaller);
PH7_PRIVATE void PH7_VmBindCallbackScope(ph7_vm *pVm, ph7_value *pCallback, ph7_value *pOut);
PH7_PRIVATE void PH7_VmByRefArgWriteBack(ph7_vm *pVm,ph7_value *pArg,sxi32 iPreFlags);
PH7_PRIVATE sxi32 VmFiberSetupFrame(ph7_vm *pVm, ph7_exec_ctx *pExecCtx, ph7_class_instance *pClosureThis, int nArg, ph7_value **apArg, const SyString *aArgName, int bStrict, ph7_class *pSelfHint, int bCallSiteInMsg, int bAliasByRef);
PH7_PRIVATE sxi32 VmCtxBindNamedArgs(ph7_vm *pVm, ph7_vm_func *pFunc, VmCallArgMap *pMap, sxu32 nActual, ph7_value **apIn, ph7_value **apOut, SyString *aOutName, int *pnOut, sxi32 *piHole);
PH7_PRIVATE sxi32 VmCtxThrowNamedHole(ph7_vm *pVm, ph7_vm_func *pFunc, ph7_class *pSelfHint, sxi32 iHole);
PH7_PRIVATE ph7_generator * VmGeneratorExtractCtx(ph7_vm *pVm, ph7_value *pGenObj);
PH7_PRIVATE int PH7_VmGeneratorIsClosed(ph7_vm *pVm, ph7_class_instance *pThis);
PH7_PRIVATE int PH7_VmGeneratorYieldsByRef(ph7_vm *pVm, ph7_class_instance *pThis);
PH7_PRIVATE sxu32 PH7_VmGeneratorYieldSlot(ph7_vm *pVm, ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_VmGeneratorPrime(ph7_vm *pVm, ph7_class_instance *pThis);
PH7_PRIVATE ph7_exec_ctx * VmNewExecCtx(ph7_vm *pVm, ph7_vm_func *pFunc);
PH7_PRIVATE ph7_generator * VmNewGenerator(ph7_vm *pVm, ph7_exec_ctx *pCtx);
PH7_PRIVATE void VmReleaseExecCtx(ph7_vm *pVm, ph7_exec_ctx *pCtx);
PH7_PRIVATE void VmReleaseGenerator(ph7_vm *pVm, ph7_generator *pGen);
PH7_PRIVATE sxi32 VmResumeCtx(ph7_vm *pVm, ph7_exec_ctx *pCtx, ph7_value *pResumeValue, ph7_value *pResult);
/* vm_include.c function prototypes (rows stay in vm.c's aVmFunc[]) */
PH7_PRIVATE sxi32 VmMountUserClass(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE sxi32 VmEvalChunk(ph7_vm *pVm,ph7_context *pCtx,SyString *pChunk,int iFlags,int bTrueReturn);
PH7_PRIVATE SyString * PH7_VmExecutingUnitFile(ph7_vm *pVm);
PH7_PRIVATE ph7_vm_func * PH7_VmPreludeBuiltinFrame(ph7_vm *pVm,SyString **ppFile,sxu32 *pnLine);
PH7_PRIVATE const char * PH7_CtxDiagFuncName(ph7_context *pCtx,char *zBuf,int nBuf);
PH7_PRIVATE void PH7_VmIncFramePush(ph7_vm *pVm,const char *zName,SyString *pPath);
PH7_PRIVATE void PH7_VmIncFramePop(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmIncFramePushOpening(ph7_vm *pVm,const char *zName);
PH7_PRIVATE sxi32 VmExecDeferredClass(ph7_vm *pVm,VmDeferredClass *pDefer,VmDeferredReq **ppMissing);
PH7_PRIVATE ph7_user_func * PH7_VmMagicCallFunc(ph7_vm *pVm);
PH7_PRIVATE int vm_builtin_eval(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_included_files(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_include_path(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_include(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_include_once(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_require(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_require_once(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_set_include_path(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_autoload(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_autoload_functions(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_autoload_extensions(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_autoload_call(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_classes(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_autoload_register(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_spl_autoload_unregister(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* vm_builtin_call.c — callable machinery shared with vm.c's interpreter */
PH7_PRIVATE ph7_class * PH7_VmResolveParentClass(ph7_vm *pVm);
PH7_PRIVATE const char * PH7_VmScopeKeywordRefusal(ph7_vm *pVm,const char *zCls,sxu32 nCls,
	int bClassName,char *zBuf,int nBuf);
PH7_PRIVATE void VmBoundaryPark(ph7_vm *pVm,sxi32 rc);
/*
 * The status a C->PHP dispatch answers when the callee did NOT return: the
 * builtin driving the loop must abandon it and hand the status straight out.
 * Both members matter and testing only the first is a silent wrong answer —
 * php stops an internal function the moment its callback throws, and an
 * UNCAUGHT throw comes back as PH7_ABORT (VmUncaughtException reports the
 * fatal and answers SXERR_ABORT), not as PH7_EXCEPTION. A loop that tested
 * only PH7_EXCEPTION therefore ran the callback again for every remaining
 * element — repeating its side effects and re-reporting the fatal once per
 * element. Same set VmBoundaryPark parks; see its comment.
 */
#define PH7_CALLBACK_UNWOUND(rc) ((rc) == PH7_EXCEPTION || (rc) == PH7_ABORT)
PH7_PRIVATE sxi32 PH7_VmCallCallbackByValue(ph7_vm *pVm,ph7_value *pFunc,int nArg,
	ph7_value **apArg,ph7_value *pResult,sxu32 nRefOkMask);
PH7_PRIVATE int PH7_VmClassHasNativeIterator(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE sxi32 PH7_VmCallDimAccessor(ph7_vm *pVm,ph7_class_instance *pThis,
	ph7_class_method *pMethod,ph7_value *pResult,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 VmIterCallMethod(ph7_vm *pVm,ph7_class_instance *pThis,const char *zName,sxu32 nLen,ph7_value *pResult);
PH7_PRIVATE sxi32 VmCallClassMethodLsb(ph7_vm *pVm,ph7_class *pCalled,ph7_class_instance *pThis,
	ph7_class_method *pMethod,ph7_value *pResult,int nArg,ph7_value **apArg,VmCallArgMap *pMap);
PH7_PRIVATE sxi32 VmCallClassMethodWithMap(ph7_vm *pVm,ph7_class_instance *pThis,
	ph7_class_method *pMethod,ph7_value *pResult,int nArg,
	ph7_value **apArg,VmCallArgMap *pMap);
PH7_PRIVATE sxi32 VmCallObjectInvoke(ph7_vm *pVm,ph7_class_instance *pThis,
	int nArg,ph7_value **apArg,ph7_value *pResult,VmCallArgMap *pMap);
PH7_PRIVATE sxi32 VmRaiseNotCallable(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_VmForbidDynamicCall(ph7_context *pCtx);
PH7_PRIVATE int vm_builtin_func_num_args(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_func_get_arg(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_func_get_args(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_func_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_is_callable(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_get_defined_func(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_register_shutdown_function(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_register_tick_function(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int vm_builtin_unregister_tick_function(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin.c function prototypes */
PH7_PRIVATE void PH7_RegisterBuiltInFunction(ph7_vm *pVm);
/* builtin_hash.c function prototypes */
#ifndef PH7_DISABLE_BUILTIN_FUNC
/* Binary-to-hex consumer shared by bin2hex() (builtin.c) and the hash
 * builtins (builtin_hash.c). */
PH7_PRIVATE int HashConsumer(const void *pData,unsigned int nLen,void *pUserData);
#ifndef PH7_DISABLE_HASH_FUNC
PH7_PRIVATE int PH7_builtin_md5(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_sha1(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_crc32(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_hmac(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_hmac_algos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_init(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_update(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_final(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_copy(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_pbkdf2(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_hkdf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_hmac_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_update_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_update_stream(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_VmInstallHashContext(ph7_vm *pVm);
/* php's one hash_init() flag: request an HMAC rather than a plain digest. */
#define PH7_HASH_HMAC 1
PH7_PRIVATE int PH7_builtin_hash_equals(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hash_algos(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_DISABLE_HASH_FUNC */
PH7_PRIVATE int PH7_builtin_crypt(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_password_algos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_password_hash(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_password_verify(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_password_get_info(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_password_needs_rehash(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
/* builtin_fmt.c function prototypes (PH7_NEED_FMT_AND_INI: compiled whenever
 * disk I/O is enabled, independently of PH7_DISABLE_BUILTIN_FUNC) */
#ifndef PH7_DISABLE_DISK_IO
PH7_PRIVATE int PH7_builtin_sprintf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_printf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_vprintf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_vsprintf(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_DISABLE_DISK_IO */
#include <signal.h>   /* sig_atomic_t: PH7_PcntlAsyncPending, read at the fetch point */
/*
 * ext/pcntl (builtin_pcntl.c). These four are OUTSIDE every guard because the
 * engine links against them in every build: vm_exec.c reads the flag at its
 * fetch point, vm.c registers the constants and releases the state. Where the
 * extension is not compiled in -- Windows, or a build with no builtins -- the
 * flag is simply always zero and the three functions are no-ops.
 */
extern volatile sig_atomic_t PH7_PcntlAsyncPending;
/* max_execution_time: the timer raises this AND the flag above, so the fetch
 * point's one test covers both. */
extern volatile sig_atomic_t PH7_TimeLimitPending;
PH7_PRIVATE void PH7_VmApplyTimeLimit(ph7_vm *pVm,sxi64 iSeconds);
PH7_PRIVATE void PH7_PcntlDrainAsync(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_PcntlDrainTick(ph7_vm *pVm);
PH7_PRIVATE void PH7_PcntlVmRelease(ph7_vm *pVm);
PH7_PRIVATE void PH7_RegisterPcntlConstants(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInstallPcntl(ph7_vm *pVm);
/* Its uncatchable `Error installing signal handler for %d`, which lives with the
 * engine's other clean-halt fatals in vm_error.c rather than with the extension. */
PH7_PRIVATE sxi32 PH7_VmSignalInstallFatal(ph7_vm *pVm,int signo);
#if defined(PH7_ENABLE_THREADS)
/* Drop this process to single-threaded mode in the CHILD of a fork() (api.c).
 * Declared beside pcntl's names because pcntl_fork() is its only caller, but it
 * belongs to the library core and is built wherever threads are. */
PH7_PRIVATE void PH7_LibForkChild(void);
#endif
/* php's syslog trio (builtin_syslog.c). Not an extension -- ext/standard, and
 * therefore present on every platform php is. */
PH7_PRIVATE void PH7_RegisterSyslogConstants(ph7_vm *pVm);
PH7_PRIVATE void PH7_SyslogVmRelease(ph7_vm *pVm);
/* nl_langinfo() and its item constants (builtin_langinfo.c); none on Windows. */
PH7_PRIVATE void PH7_RegisterLanginfoConstants(ph7_vm *pVm);
#if !defined(PH7_DISABLE_BUILTIN_FUNC) && !defined(__WINNT__)
PH7_PRIVATE int PH7_builtin_nl_langinfo(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif
/* (every build: the tiny one compiles their callers too) */
PH7_PRIVATE void PH7_VmMarkCtorStateClasses(ph7_vm *pVm);
PH7_PRIVATE sxu32 PH7_VmHostSlotByRefMask(const ph7_user_func *pFunc,const VmCallArgMap *pMap,sxu32 nSlot);
PH7_PRIVATE int PH7_ExceptionInitProps(ph7_context *pCtx,ph7_class_instance *pThis,int nArg,ph7_value **apArg,int iPrev);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE int PH7_builtin_openlog(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_syslog(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_closelog(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif
/* builtin_parse.c function prototypes */
#ifndef PH7_DISABLE_BUILTIN_FUNC
/* HTML entity escape engine: shared by the htmlspecialchars/htmlentities
 * family (builtin.c) and filter_var's SANITIZE filters (builtin_parse.c). */
/* The charsets the HTML entity family models -- php's fourteen. ISO-8859-1's
 * byte IS its code point; the seven after it are single-byte code pages mapped
 * through a table; the last five are php's "partial support" multibyte sets,
 * which it validates and passes through but never names an entity for. */
#define PH7_HTML_CS_UTF8      0
#define PH7_HTML_CS_LATIN1    1
#define PH7_HTML_CS_CP1252    2
#define PH7_HTML_CS_LATIN9    3   /* ISO-8859-15 */
#define PH7_HTML_CS_CP1251    4
#define PH7_HTML_CS_ISO8859_5 5
#define PH7_HTML_CS_CP866     6
#define PH7_HTML_CS_MACROMAN  7
#define PH7_HTML_CS_KOI8R     8
#define PH7_HTML_CS_BIG5      9
#define PH7_HTML_CS_GB2312    10
#define PH7_HTML_CS_BIG5HKSCS 11
#define PH7_HTML_CS_SJIS      12
#define PH7_HTML_CS_EUCJP     13
#define PH7_HTML_CS_SINGLE(cs) ((cs) >= PH7_HTML_CS_LATIN1 && (cs) <= PH7_HTML_CS_KOI8R)
#define PH7_HTML_CS_MULTI(cs)  ((cs) >= PH7_HTML_CS_BIG5)
PH7_PRIVATE void HtmlEscape(ph7_context *pCtx,const char *zIn,int nIn,int iFlags,int bAll,int bDoubleEncode,int iCs);
PH7_PRIVATE void PH7_HtmlSpecialCharsBlob(SyBlob *pOut,const char *zIn,int nIn,int iFlags,int bDoubleEncode);
PH7_PRIVATE void HtmlUnescape(ph7_context *pCtx,const char *zIn,int nIn,int iFlags,int bFull,int iCs);
PH7_PRIVATE int HtmlCheckCharset(ph7_context *pCtx,int nArg,ph7_value **apArg,int idx);
PH7_PRIVATE void HtmlTranslationTable(ph7_context *pCtx,int iTable,int iFlags,int iCs);
PH7_PRIVATE int PH7_builtin_filter_var(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_filter_input(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_filter_list(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_filter_id(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_filter_has_var(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_filter_var_array(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_filter_input_array(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_alnum(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_alpha(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_cntrl(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_digit(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_xdigit(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_graph(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_print(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_punct(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_space(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_lower(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ctype_upper(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_base64_encode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_base64_decode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_Base64DecodePhp(const unsigned char *zIn,sxu32 nLen,int strict,unsigned char *zOut);
/* php's rfc2397 header grammar (vfs_io_driver.c): the data:// opener's and its metadata's */
PH7_PRIVATE const char * PH7_DataUriHeader(const char *zPath,sxu32 nLen,sxu32 *pnPayload,int *pbBase64,
	void (*xPair)(const char *,sxu32,const char *,sxu32,void *),void *pUser);
PH7_PRIVATE int PH7_builtin_convert_uuencode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_convert_uudecode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_urlencode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_rawurlencode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_http_build_query(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_parse_str(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE void PH7_ParseCookieString(ph7_context *pCtx,const char *zIn,int nByte,ph7_value *pArray);
PH7_PRIVATE void PH7_ParsePostBody(ph7_context *pCtx,const char *zIn,int nByte,ph7_value *pArray,sxi64 nMaxVars);
PH7_PRIVATE sxi64 PH7_ParseQueryString(ph7_context *pCtx,const char *zIn,int nByte,
	ph7_value *pArray,int bCountOnly,void (*xConv)(ph7_context *,SyBlob *,void *),void *pConvArg);
PH7_PRIVATE int PH7_builtin_urldecode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_rawurldecode(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
#ifndef PH7_DISABLE_DISK_IO
PH7_PRIVATE int PH7_builtin_str_getcsv(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strip_tags(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_parse_ini_string(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_DISABLE_DISK_IO */
/* builtin_string.c function prototypes */
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE int PH7_builtin_addcslashes(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_addslashes(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bin2hex(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_chr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_chunk_split(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_explode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_get_html_translation_table(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_htmlentities(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_html_entity_decode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_htmlspecialchars(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_htmlspecialchars_decode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_implode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_lcfirst(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_levenshtein(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ltrim(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_nl2br(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_hebrev(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ord(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_quotemeta(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_rtrim(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_similar_text(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_soundex(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_rot13(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_metaphone(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin_pack.c — the binary-string pair */
PH7_PRIVATE int PH7_builtin_pack(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_unpack(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin_bcmath.c -- ext/bcmath: arbitrary-precision decimal arithmetic */
PH7_PRIVATE int PH7_builtin_bcadd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcsub(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcmul(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bccomp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcdiv(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcmod(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcdivmod(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcpow(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcpowmod(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcsqrt(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcround(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcfloor(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bcceil(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_VmInstallBcMath(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInstallUri(ph7_vm *pVm);
PH7_PRIVATE int PH7_builtin_bcscale(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin_calendar.c -- ext/calendar: the serial day number and its calendars */
PH7_PRIVATE int PH7_builtin_gregoriantojd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jdtogregorian(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_juliantojd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jdtojulian(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_frenchtojd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jdtofrench(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jewishtojd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jdtojewish(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_cal_info(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* posix (builtin_posix.c) -- php builds no ext/posix on Windows, and neither
 * does this, so every name below is absent there. */
#ifndef __WINNT__
/* ext/pcntl's own builtins (builtin_pcntl.c); the names the engine links against
 * in EVERY build are declared above, outside both guards. */
PH7_PRIVATE int PH7_builtin_pcntl_fork(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_waitpid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_waitid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wait(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_signal(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_signal_get_handler(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_signal_dispatch(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_sigprocmask(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_sigwaitinfo(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_sigtimedwait(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wifexited(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wifstopped(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wifcontinued(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wifsignaled(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wexitstatus(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wtermsig(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_wstopsig(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_exec(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_alarm(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_get_last_error(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_getpriority(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_setpriority(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_strerror(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_async_signals(ph7_context *pCtx,int nArg,ph7_value **apArg);
#ifdef __linux__
PH7_PRIVATE int PH7_builtin_pcntl_unshare(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_getcpuaffinity(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_setcpuaffinity(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pcntl_getcpu(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif
PH7_PRIVATE int PH7_builtin_posix_kill(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getpid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getppid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getuid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_setuid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_geteuid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_seteuid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getgid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_setgid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getegid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_setegid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getgroups(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getlogin(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getpgrp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_setsid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_setpgid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getpgid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getsid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_uname(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_times(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_ctermid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_ttyname(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_isatty(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getcwd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_mkfifo(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_mknod(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_access(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_eaccess(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getgrnam(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getgrgid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getpwnam(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getpwuid(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_getrlimit(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_setrlimit(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_get_last_error(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_strerror(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_initgroups(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_sysconf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_pathconf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_posix_fpathconf(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* __WINNT__ */
/* fileinfo (builtin_fileinfo.c) -- php's ext/fileinfo, over PHL's own signature
 * table rather than a magic database file. */
#ifdef PH7_ENABLE_ZLIB
/* vm_openssl.c / vm_openssl_x509.c */
PH7_PRIVATE sxi32 PH7_VmInstallOpenSsl(ph7_vm *pVm);
PH7_PRIVATE const ph7_builtin_func * PH7_OpenSslFuncTable(sxu32 *pnEntry);
PH7_PRIVATE sxi32 PH7_VmInstallOpenSslX509(ph7_vm *pVm);
PH7_PRIVATE const ph7_builtin_func * PH7_OpenSslX509FuncTable(sxu32 *pnEntry);
PH7_PRIVATE void PH7_SslVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_SslVmRelease(ph7_vm *pVm);
/* ext/zip: the ZipArchive class, its ten deprecated procedural verbs and the
 * read-only `zip://` wrapper. It rides ext/zlib's build guard because php's own
 * requires zlib -- a deflated member is the format's normal case. */
#ifdef PH7_ENABLE_ZLIB
PH7_PRIVATE sxi32 PH7_VmInstallZip(ph7_vm *pVm);
PH7_PRIVATE const ph7_builtin_func * PH7_ZipFuncTable(sxu32 *pnEntry);
PH7_PRIVATE int PH7_ZipStreamIs(const ph7_io_stream *pStream);
PH7_PRIVATE int PH7_ZipStreamViaWrapper(void *pHandle);
#endif
PH7_PRIVATE void PH7_ZipVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_ZipVmRelease(ph7_vm *pVm);
/* The name get_resource_type() gives one of ext/zip's two procedural handles,
 * or 0 when the resource is not one of them. */
PH7_PRIVATE const char * PH7_ZipResourceType(void *pResource);
PH7_PRIVATE sxi32 PH7_VmInstallZlib(ph7_vm *pVm);
PH7_PRIVATE const ph7_builtin_func * PH7_ZlibFuncTable(sxu32 *pnEntry);
PH7_PRIVATE void PH7_ZlibVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_ZlibVmRelease(ph7_vm *pVm);
PH7_PRIVATE void PH7_ZlibArmOpen(ph7_vm *pVm,int iLevel,int iStrategy);
PH7_PRIVATE void PH7_ZlibArmDirect(ph7_vm *pVm,int bDirect);
PH7_PRIVATE int PH7_ZlibStreamIs(const ph7_io_stream *pStream);
/* php's gz stream end: libz's gzeof(), true once a read has drained the last
 * member (not only once a read comes back empty, as for a plain file). */
PH7_PRIVATE int PH7_ZlibStreamDrained(void *pHandle);
PH7_PRIVATE int PH7_ZlibFilterCreate(phl_stream_filter *pFilter,ph7_value *pParams);
PH7_PRIVATE int PH7_ZlibFilterRun(phl_stream_filter *pFilter,phl_brigade *pIn,
	phl_brigade *pOut,int iFlags);
PH7_PRIVATE void PH7_ZlibFilterClose(phl_stream_filter *pFilter);
extern const ph7_io_stream sZLIB_Stream;
extern const ph7_io_stream sZIP_Stream;
#endif
PH7_PRIVATE void PH7_VmAddResponseHeader(ph7_vm *pVm,const char *zName,const char *zValue);
PH7_PRIVATE sxi32 PH7_VmInstallPhar(ph7_vm *pVm);
/* The directory-iterator methods a Phar INHERITS, which its parent's bodies hand
 * to the archive: PH7_PharIterBody() answers the archive's body for one of them,
 * or 0 when the receiver is not a Phar/PharData. */
#define PH7_PHAR_IT_REWIND      0
#define PH7_PHAR_IT_VALID       1
#define PH7_PHAR_IT_KEY         2
#define PH7_PHAR_IT_CURRENT     3
#define PH7_PHAR_IT_NEXT        4
#define PH7_PHAR_IT_FILENAME    5
#define PH7_PHAR_IT_PATHNAME    6
#define PH7_PHAR_IT_HASCHILDREN 7
#define PH7_PHAR_IT_GETCHILDREN 8
#define PH7_PHAR_IT_SUBPATH     9
#define PH7_PHAR_IT_SUBPATHNAME 10
PH7_PRIVATE ProchHostFunction PH7_PharIterBody(ph7_class_instance *pThis,sxi32 iOp);
PH7_PRIVATE int PH7_PharStreamIs(const ph7_io_stream *pStream);
PH7_PRIVATE int PH7_PharUrlStat(ph7_vm *pVm,const char *zPath,ph7_int64 *aVal);
PH7_PRIVATE int PH7_PharCanonicalUrl(ph7_vm *pVm,const char *zPath,int nPath,SyBlob *pOut);
/* What PH7_PharPathOp() was asked to do. Mirrors vfs.c's VFS_POP_* codes, which
 * are file-local. */
#define PHAR_PATHOP_UNLINK 0
#define PHAR_PATHOP_RENAME 1
#define PHAR_PATHOP_MKDIR  2
#define PHAR_PATHOP_CHMOD  3
#define PHAR_PATHOP_RMDIR  4
PH7_PRIVATE int PH7_PharPathOp(ph7_context *pCtx,const char *zPath,const char *zDest,int eOp);
PH7_PRIVATE int PH7_VmSerializeValue(ph7_context *pCtx,ph7_value *pIn,SyBlob *pOut);
PH7_PRIVATE void PH7_VmSerShareBegin(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmSerShareNext(ph7_vm *pVm,int isRef,sxu32 nSlot);
PH7_PRIVATE void PH7_VmSerShareEnd(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmUnserShareBegin(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmUnserShareEnd(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmUnserializeEntry(ph7_context *pCtx,const char *zIn,int nByte,int *pnRead,
	ph7_value *pArray,const char *zKey,sxu32 nKey);
extern const ph7_io_stream sPHAR_Stream;
PH7_PRIVATE sxi32 PH7_VmInstallFileinfo(ph7_vm *pVm);
PH7_PRIVATE int PH7_builtin_finfo_open(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_finfo_close(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_finfo_set_flags(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_finfo_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_finfo_buffer(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mime_content_type(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* gettext (builtin_gettext.c) */
PH7_PRIVATE int PH7_builtin_textdomain(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bindtextdomain(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_bind_textdomain_codeset(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_gettext(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_dgettext(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_dcgettext(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ngettext(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_dngettext(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_dcngettext(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_cal_days_in_month(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_cal_to_jd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_cal_from_jd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jddayofweek(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jdmonthname(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_unixtojd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_jdtounix(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_easter_days(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_easter_date(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin_image.c -- ext/standard's image surface: the IMAGETYPE_* space and
 * the container readers behind getimagesize(). */
PH7_PRIVATE const char * PH7_ImageTypeMime(ph7_int64 iType);
PH7_PRIVATE int PH7_builtin_image_type_to_mime_type(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_image_type_to_extension(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iptcparse(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_iptcembed(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getimagesize(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getimagesizefromstring(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* builtin_scanf.c -- sscanf() and the scanner fscanf() (vfs_stream.c) shares. */
PH7_PRIVATE sxi32 PH7_ScanfRun(ph7_context *pCtx,const char *zStr,int nStr,
	const char *zFmt,int nFmt,ph7_value **apVar,int nVar);
PH7_PRIVATE int PH7_builtin_sscanf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fscanf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strcasecmp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strcmp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strcoll(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_contains(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strcspn(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_ends_with(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stripos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stripslashes(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stripcslashes(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_quoted_printable_encode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_quoted_printable_decode(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stristr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strlen(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strnatcmp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_version_compare(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strncasecmp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strncmp(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_pad(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strpbrk(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strpos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strrchr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_repeat(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_replace(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strrev(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strripos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strrpos(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_shuffle(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_split(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_count_chars(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strspn(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_starts_with(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strstr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strtok(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strtolower(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strtoupper(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_strtr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_str_word_count(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_substr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_substr_compare(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_substr_count(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_substr_replace(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_trim(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ucfirst(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ucwords(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_wordwrap(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
/* hashmap.c function prototypes */
PH7_PRIVATE ph7_hashmap * PH7_NewHashmap(ph7_vm *pVm,sxu32 (*xIntHash)(sxi64),sxu32 (*xBlobHash)(const void *,sxu32));
PH7_PRIVATE sxi32 PH7_HashmapCreateSuper(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_HashmapRelease(ph7_hashmap *pMap,int FreeDS);
PH7_PRIVATE void  PH7_HashmapUnref(ph7_hashmap *pMap);
PH7_PRIVATE sxi32 PH7_HashmapLookup(ph7_hashmap *pMap,ph7_value *pKey,ph7_hashmap_node **ppNode);
PH7_PRIVATE sxi32 PH7_HashmapInsert(ph7_hashmap *pMap,ph7_value *pKey,ph7_value *pVal);
PH7_PRIVATE int PH7_HashmapAppendIsFull(ph7_hashmap *pMap);
PH7_PRIVATE sxi32 PH7_HashmapInsertByRef(ph7_hashmap *pMap,ph7_value *pKey,sxu32 nRefIdx);
PH7_PRIVATE sxi32 PH7_HashmapCopyElem(ph7_hashmap *pDest,ph7_value *pKey,ph7_hashmap_node *pEntry);
PH7_PRIVATE int PH7_HighlightFileText(ph7_context *pCtx,const unsigned char *zIn,sxu32 nIn,int bShebang,SyBlob *pOut);
PH7_PRIVATE int PH7_HighlightFileOut(ph7_context *pCtx,const unsigned char *zIn,sxu32 nIn,int bShebang);
PH7_PRIVATE int PH7_IsReservedClassName(const SyString *pName);
PH7_PRIVATE sxi32 PH7_HashmapMerge(ph7_hashmap *pSrc,ph7_hashmap *pDest);
PH7_PRIVATE sxi32 PH7_HashmapUnion(ph7_hashmap *pLeft,ph7_hashmap *pRight);
PH7_PRIVATE void PH7_HashmapUnlinkNode(ph7_hashmap_node *pNode,int bRestore);
PH7_PRIVATE sxi32 PH7_HashmapDup(ph7_hashmap *pSrc,ph7_hashmap *pDest);
PH7_PRIVATE sxi32 PH7_HashmapDupMaterialized(ph7_hashmap *pSrc,ph7_hashmap *pDest);
PH7_PRIVATE ph7_hashmap * PH7_HashmapCowSeparate(ph7_vm *pVm,ph7_value *pValue);
PH7_PRIVATE sxi32 PH7_HashmapCmp(ph7_hashmap *pLeft,ph7_hashmap *pRight,int bStrict,int iNest);
PH7_PRIVATE void PH7_HashmapRegisterForeachStep(ph7_hashmap *pMap,ph7_foreach_step *pStep);
PH7_PRIVATE int PH7_HashmapStepNext(ph7_foreach_step *pStep,sxu32 *pnSlot,ph7_hashmap_node **ppNode,sxi64 *piKey);
PH7_PRIVATE void PH7_HashmapStepKey(ph7_hashmap_node *pNode,sxi64 iKey,ph7_value *pKey);
PH7_PRIVATE void PH7_HashmapUnregisterForeachStep(ph7_hashmap *pMap,ph7_foreach_step *pStep);
PH7_PRIVATE ph7_hashmap_node * PH7_HashmapGetNextEntry(ph7_hashmap *pMap);
PH7_PRIVATE void PH7_HashmapExtractNodeValue(ph7_hashmap_node *pNode,ph7_value *pValue,int bStore);
PH7_PRIVATE sxi32 PH7_HashmapLookupSlot(ph7_hashmap *pMap,ph7_value *pKey,sxu32 *pnSlot);
PH7_PRIVATE sxi32 PH7_HashmapLastSlot(ph7_hashmap *pMap,sxu32 *pnSlot);
PH7_PRIVATE void PH7_HashmapExtractSlotValue(ph7_hashmap *pMap,sxu32 nSlot,ph7_value *pValue,int bStore);
PH7_PRIVATE int PH7_HashmapNodeIsRef(ph7_hashmap_node *pNode);
PH7_PRIVATE void PH7_HashmapExtractNodeKey(ph7_hashmap_node *pNode,ph7_value *pKey);
PH7_PRIVATE void PH7_RegisterHashmapFunctions(ph7_vm *pVm);
/* hashmap.c engine helpers shared with hashmap_sort.c / hashmap_builtin.c */
PH7_PRIVATE ph7_value * HashmapExtractNodeValue(ph7_hashmap_node *pNode);
PH7_PRIVATE sxi32 HashmapNodeCmp(ph7_hashmap_node *pLeft,ph7_hashmap_node *pRight,int bStrict,int iNest);
PH7_PRIVATE void HashmapRehashIntNode(ph7_hashmap_node *pEntry);
PH7_PRIVATE void PH7_HashmapMoveLastAfter(ph7_hashmap *pMap,ph7_hashmap_node *pAfter);
PH7_PRIVATE sxi64 HashmapCount(ph7_hashmap *pMap,int bRecursive,int *pCycleDetected);
PH7_PRIVATE sxi32 HashmapInsertNode(ph7_hashmap *pMap,ph7_hashmap_node *pNode,int bPreserve);
PH7_PRIVATE ph7_value * HashmapNodeUnbind(ph7_vm *pVm,ph7_hashmap_node *pNode);
PH7_PRIVATE int HashmapFindValue(ph7_hashmap *pMap,ph7_value *pNeedle,ph7_hashmap_node **ppNode,int bStrict);
PH7_PRIVATE int HashmapValueStrEq(ph7_value *pA,ph7_value *pB,int bUserVisible,sxi32 *pRc);
PH7_PRIVATE sxi32 HashmapValueStrCmp(ph7_value *pA,ph7_value *pB,sxi32 *pRc);
PH7_PRIVATE sxi32 HashmapOverwrite(ph7_hashmap *pSrc,ph7_hashmap *pDest);
PH7_PRIVATE sxi32 HashmapOverwriteNode(ph7_hashmap *pDest,ph7_hashmap_node *pEntry);
PH7_PRIVATE sxi32 HashmapMerge(ph7_hashmap *pSrc,ph7_hashmap *pDest);
PH7_PRIVATE sxi32 HashmapInsert(ph7_hashmap *pMap,ph7_value *pKey,ph7_value *pVal);
PH7_PRIVATE sxi32 HashmapLookupIntKey(ph7_hashmap *pMap,sxi64 iKey,ph7_hashmap_node **ppNode);
PH7_PRIVATE sxi32 HashmapLookupBlobKey(ph7_hashmap *pMap,const void *pKey,sxu32 nKeyLen,ph7_hashmap_node **ppNode);
PH7_PRIVATE sxi32 PH7_HashmapInsertRawStrKey(ph7_hashmap *pMap,const char *zKey,sxu32 nKey,ph7_value *pValue);
PH7_PRIVATE sxi32 PH7_HashmapInsertRawKey(ph7_hashmap *pMap,const char *zKey,sxu32 nKey,ph7_value *pVal);
/* hashmap_sort.c: the node ordering primitive and the sort builtin family.
 * Shared with hashmap.c (shuffle/array_unique/array_rand) and referenced from
 * the aHashmapFunc[] registration table; compiled in every mode. */
typedef sxi32 (*ProcNodeCmp)(ph7_hashmap_node *,ph7_hashmap_node *,void *);
/* One entry as an ordering sees it: the node, plus where it stood before the
 * sort ran. php stamps every bucket the same way (Z_EXTRA), and the stamp is
 * what makes a quicksort stable for the sort builtins and what lets the
 * diff/intersect family answer in the source array's order. */
typedef struct HashmapSortEnt HashmapSortEnt;
struct HashmapSortEnt {
	ph7_hashmap_node *pNode;
	sxu32 nOrd;
};
PH7_PRIVATE void PH7_HashmapSortEntVector(HashmapSortEnt *aEnt,sxu32 n,ProcNodeCmp xCmp,void *pCmpData);
PH7_PRIVATE sxi32 PH7_HashmapFlagNodeCmp(ph7_hashmap_node *pA,ph7_hashmap_node *pB,void *pCmpData);
PH7_PRIVATE void PH7_HashmapFlagString(ph7_vm *pVm,ph7_value *pSrc,ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_HashmapUserCmp(ph7_context *pCtx,ph7_value *pCallback,ph7_value *pA,ph7_value *pB,
	int bBoolRetry,int *pCmp);
PH7_PRIVATE sxi32 PH7_HashmapShuffle(ph7_hashmap *pMap);
PH7_PRIVATE sxi32 HashmapNodeSort(ph7_hashmap *pMap,ProcNodeCmp xCmp,void *pCmpData);
PH7_PRIVATE void HashmapSortRehash(ph7_hashmap *pMap);
PH7_PRIVATE int ph7_hashmap_sort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_asort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_natsort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_arsort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_ksort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_krsort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_rsort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_usort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_uasort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_uksort(ph7_context *pCtx,int nArg,ph7_value **apArg);
/* hashmap_builtin.c function prototypes (the array_* family; referenced from
 * the aHashmapFunc[] registration table in hashmap.c; compiled in every mode) */
PH7_PRIVATE int ph7_hashmap_shuffle(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_count(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_key_exists(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_pop(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_push(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_shift(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_unshift(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_merge_recursive(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_current(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_next(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_prev(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_end(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_reset(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_simple_key(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_range(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_values(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_keys(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_merge(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_slice(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_splice(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_in_array(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_search(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_diff(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_udiff(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_diff_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_diff_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_diff_key(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_intersect(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_intersect_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_intersect_key(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_uintersect(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_diff_ukey(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_intersect_ukey(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_udiff_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_uintersect_assoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_udiff_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_uintersect_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_intersect_uassoc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_multisort(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_fill(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_fill_keys(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_combine(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_reverse(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_unique(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_flip(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_sum(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_product(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_max(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_min(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_rand(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_chunk(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_pad(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_replace(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_replace_recursive(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_filter(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_map(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_reduce(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_walk(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_walk_recursive(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_is_list(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_first(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_last(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_key_first(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_key_last(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_column(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_find(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_find_key(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_any(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_hashmap_all(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_iterator_to_array(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_iterator_count(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int ph7_iterator_apply(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_HashmapDump(SyBlob *pOut,ph7_hashmap *pMap,int ShowType,int nTab,int nDepth);
PH7_PRIVATE sxi32 PH7_HashmapDumpEntries(SyBlob *pOut,ph7_hashmap *pMap,int ShowType,int nTab,int nDepth,int bProp);
PH7_PRIVATE sxi32 PH7_HashmapWalk(ph7_hashmap *pMap,int (*xWalk)(ph7_value *,ph7_value *,void *),void *pUserData);
PH7_PRIVATE int PH7_HashmapIsList(ph7_hashmap *pMap);
/* php's key fold, shared with the diagnostics that must print a key the way the
 * LOOKUP saw it. Leaves a non-integer key as a printable string value. */
PH7_PRIVATE int PH7_HashmapKeyIsInt(ph7_value *pKey);
PH7_PRIVATE int PH7_HashmapCowShared(ph7_vm *pVm,ph7_value *pValue);
/* php value-name helper (true/false/class-name/null); used by the range()/
 * array_rand() domain-error messages in hashmap.c, which are compiled in every
 * mode, so it must stay outside the PH7_DISABLE_DISK_IO guard. */
PH7_PRIVATE const char *VmValueGivenName(ph7_value *pVal,char *zBuf,sxu32 nBuf);
PH7_PRIVATE sxi32 VmAutoInitArrayRefused(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pSlot);
PH7_PRIVATE sxi32 VmAutoInitArrayRefusedRef(ph7_vm *pVm,sxu32 nIdx,ph7_value *pSlot);
PH7_PRIVATE sxi32 VmEnforcePropertyTypeOnRefBind(ph7_vm *pVm,VmClassAttr *pTgtAttr,sxu32 nSrcIdx,ph7_value *pValue);
PH7_PRIVATE void PH7_ReflectInterfacesOf(ph7_vm *pVm,ph7_class *pClass,SySet *pOut);
/* Outcomes of php's STRING-container offset rules (VmStringOffsetResolve). */
#define VM_STROFF_OK      0  /* *piOfft holds php's offset */
#define VM_STROFF_REJECT  1  /* php's TypeError; pMsg carries its message */
#define VM_STROFF_MISS    2  /* lenient context: answer "not set", say nothing */
/* ...and its DIAGNOSTIC LEVEL, of which php has three, not two:
 *   VM_STROFF_LOUD      a real read or write: every warning, and an offset TYPE
 *                       php refuses is the TypeError.
 *   VM_STROFF_COALESCE  a `??` / `??=` fetch: the NOT-SET diagnostics are
 *                       suppressed (no `Uninitialized string offset`, and a
 *                       refused offset TYPE answers "not set"), and so is the
 *                       null/bool/float CAST notice — but the offset SHAPE
 *                       warning still fires and the offset is still read:
 *                       `$s["1x"] ?? "d"` warns `Illegal string offset "1x"`
 *                       and answers `$s[1]`.
 *   VM_STROFF_ISSET     isset()/empty()/unset(): fully quiet, every shape.
 *   VM_STROFF_UNSETBASE an INTERMEDIATE subscript of an unset chain
 *                       (`unset($s[k][0])`, `unset($s[k]->p)`): php reads the
 *                       offset to hand it on, so the CAST notice fires as in a
 *                       real write, but the int-then-garbage warning does not
 *                       (`unset($s["1x"][0])` says nothing about "1x") and an
 *                       offset TYPE php refuses is not the read's TypeError —
 *                       it is the unset's own `Cannot unset string offsets`,
 *                       which the caller raises on REJECT at this level.
 */
#define VM_STROFF_LOUD      0
#define VM_STROFF_COALESCE  1
#define VM_STROFF_ISSET     2
#define VM_STROFF_UNSETBASE 3
PH7_PRIVATE int VmStringOffsetResolve(ph7_vm *pVm,ph7_value *pIdx,int iLevel,sxi64 *piOfft,SyBlob *pMsg);
PH7_PRIVATE sxi32 VmStringOffsetWrite(ph7_vm *pVm,ph7_value *pStr,sxi64 iRawOfft,ph7_value *pVal);
/* Numeric-string classifier — php's is_numeric_string() grammar — shared from
 * hashmap.c (range/array_rand) for the stage-2 ZPP domain-error sweep
 * RangeStrToNumber only ever returns ERROR/LONG/DOUBLE; the
 * STRING/DIGIT codes are range()-internal endpoint tags. range() and array_rand()
 * are core builtins compiled in every mode, so these must stay outside the
 * PH7_DISABLE_DISK_IO guard. */
#define RANGE_IN_ERROR   0
#define RANGE_IN_LONG    1
#define RANGE_IN_DOUBLE  2
#define RANGE_IN_STRING  3
#define RANGE_IN_DIGIT   4
PH7_PRIVATE sxu8 RangeStrToNumber(const char *zIn,sxu32 nLen,sxi64 *pLong,double *pDouble);
#ifndef PH7_DISABLE_DISK_IO
PH7_PRIVATE int PH7_HashmapValuesToSet(ph7_hashmap *pMap,SySet *pOut);
/* builtin.c function prototypes */
PH7_PRIVATE sxi32 PH7_InputFormat(int (*xConsumer)(ph7_context *,const char *,int,void *),
	ph7_context *pCtx,const char *zIn,int nByte,int nArg,ph7_value **apArg,void *pUserData,int vf,int nFixed);
PH7_PRIVATE sxi32 PH7_FormatCheckFormatArg(ph7_context *pCtx,ph7_value *pArg,int iArg);
PH7_PRIVATE sxi32 PH7_CheckStreamArg(ph7_context *pCtx,ph7_value *pArg,int iArg,const char *zName);
/* $escape = "" disables escape processing: a sentinel outside 0..255 so no byte
 * of a field can ever compare equal to it. */
#define PH7_CSV_NO_ESCAPE 256
/* Cursor of the incremental "is this record still open?" scan (see
 * PH7_CsvScanOpen); fgetcsv() keeps one per record it is assembling. */
typedef struct PH7_CsvScan PH7_CsvScan;
struct PH7_CsvScan {
	int iState;   /* 0 field start, 1 unquoted, 2 inside the enclosure, 3 past it */
	sxu32 nPos;   /* how much of the record has been scanned */
};
PH7_PRIVATE void PH7_CsvScanInit(PH7_CsvScan *pScan);
PH7_PRIVATE int PH7_CsvScanOpen(PH7_CsvScan *pScan,const char *zIn,sxu32 nByte,
	int delim,int encl,int escape);
PH7_PRIVATE sxi32 PH7_ProcessCsv(ph7_value *pArray,const char *zInput,int nByte,
	int delim,int encl,int escape,int *pbOpen);
PH7_PRIVATE sxi32 PH7_CsvCharArg(ph7_context *pCtx,ph7_value *pArg,int iArg,
	const char *zName,int bAllowEmpty,int *pChar);
PH7_PRIVATE sxi32 PH7_StripTagsFromString(ph7_context *pCtx,const char *zIn,int nByte,const char *zTaglist,int nTaglen,int bTagSpaces);
PH7_PRIVATE sxi32 PH7_ParseIniString(ph7_context *pCtx,const char *zIn,sxu32 nByte,int bProcessSection,int iScannerMode,const char *zFile);
#endif /* PH7_DISABLE_BUILTIN_FUNC || PH7_DISABLE_DISK_IO */
/* Constant lookup by name: unguarded because the php.ini value grammar (vm.c,
 * VmIniExprOperand) substitutes a constant for a bare identifier, and that runs
 * in every build. [[tiny-build-disk-io-guard-fragility]] */
PH7_PRIVATE int PH7_VmQueryConstant(ph7_vm *pVm,const char *zName,sxu32 nName,ph7_value *pOut);
PH7_PRIVATE int PH7_ExpandBuiltinConstant(ph7_vm *pVm,const char *zName,sxu32 nName,ph7_value *pOut);
/* Natural-order compare: unguarded because hashmap.c's SORT_NATURAL path (always
 * compiled) uses it, even in the tiny build. [[tiny-build-disk-io-guard-fragility]] */
PH7_PRIVATE int PH7_StrNatCmp(const char *zA,int nA,const char *zB,int nB,int bFold);
/* oo.c function prototypes */
PH7_PRIVATE ph7_class * PH7_NewRawClass(ph7_vm *pVm,const SyString *pName,sxu32 nLine);
PH7_PRIVATE ph7_class_attr * PH7_NewClassAttr(ph7_vm *pVm,const SyString *pName,sxu32 nLine,sxi32 iProtection,sxi32 iFlags);
PH7_PRIVATE ph7_class_method * PH7_NewClassMethod(ph7_vm *pVm,ph7_class *pClass,const SyString *pName,sxu32 nLine,
	sxi32 iProtection,sxi32 iFlags,sxi32 iFuncFlags);
PH7_PRIVATE ph7_class_method * PH7_ClassExtractMethod(ph7_class *pClass,const char *zName,sxu32 nByte);
PH7_PRIVATE int PH7_ClassMethodIsHook(const char *zName,sxu32 nByte);
PH7_PRIVATE ph7_class_attr   * PH7_ClassExtractAttribute(ph7_class *pClass,const char *zName,sxu32 nByte);
PH7_PRIVATE ph7_class_attr   * PH7_ClassExtractConstant(ph7_class *pClass,const char *zName,sxu32 nByte);
PH7_PRIVATE sxi32 PH7_ClassInstallAttr(ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 PH7_ClassInstallMethod(ph7_class *pClass,ph7_class_method *pMeth);
PH7_PRIVATE int PH7_MagicMethodMustBePublic(const SyString *pName);
PH7_PRIVATE sxi32 PH7_VmCallMagicMethod(ph7_vm *pVm,ph7_class_instance *pThis,
	ph7_class_method *pMethod,ph7_value *pResult,int nArg,ph7_value **apArg);
PH7_PRIVATE SyString * PH7_VmImplicitCallerArm(ph7_vm *pVm);
PH7_PRIVATE SyString * PH7_VmReachingNativeName(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmCallMagicMethodLsb(ph7_vm *pVm,ph7_class *pCalled,ph7_class_instance *pThis,
	ph7_class_method *pMethod,ph7_value *pResult,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_ClassInherit(ph7_gen_state *pGen,ph7_class *pSub,ph7_class *pBase);
PH7_PRIVATE sxi32 PH7_ClassCheckInterfaceProps(ph7_gen_state *pGen,ph7_class *pSub);
PH7_PRIVATE sxi32 PH7_ClassSettleObligations(ph7_vm *pVm,VmClassObligeSet *pSet);
PH7_PRIVATE sxi32 PH7_ClassUseTrait(ph7_gen_state *pGen,ph7_class *pClass,ph7_class *pTrait);
PH7_PRIVATE sxi32 PH7_ClassCheckTraitRequirements(ph7_gen_state *pGen,ph7_class *pClass,ph7_class *pTrait);
PH7_PRIVATE sxi32 PH7_ClassBindTraitRequirement(ph7_gen_state *pGen,ph7_class *pClass,
	ph7_class_method *pMeth,const char *zName,sxu32 nName,ph7_class_method *pInstall);
PH7_PRIVATE sxi32 PH7_ClassInterfaceInherit(ph7_class *pSub,ph7_class *pBase);
PH7_PRIVATE sxi32 PH7_ClassInterfaceCheckRedeclare(ph7_gen_state *pGen,ph7_class *pSub,ph7_class *pParent);
PH7_PRIVATE sxi32 PH7_ClassImplement(ph7_class *pMain,ph7_class *pInterface);
PH7_PRIVATE ph7_class_instance * PH7_NewClassInstance(ph7_vm *pVm,ph7_class *pClass);
PH7_PRIVATE sxu32 PH7_VmTakeObjHandle(ph7_vm *pVm);
/* One handle a `new` took before its constructor arguments ran: the operand stack it
 * stands on and the slot its arguments start at, which is where the real pass finds it
 * again. A named class's name stands in that slot until the arguments run; an anonymous
 * class's name is pushed after them, so its slot is the first argument's -- the slot a
 * `new` written AS that argument stands on too, and only the kind tells them apart. */
typedef struct VmNewObjId VmNewObjId;
struct VmNewObjId
{
	const ph7_value *pStack; /* The operand stack of the activation running the `new` */
	sxu32 nSlot;             /* Its class-name slot on that stack */
	sxu32 nObjId;            /* The handle */
	int bAnon;               /* Taken by an anonymous class's screen (see above) */
};
PH7_PRIVATE void PH7_VmNewObjIdUnwind(ph7_vm *pVm,const ph7_value *pStack,sxi32 iDepth);
PH7_PRIVATE ph7_class_instance * PH7_CloneClassInstance(ph7_class_instance *pSrc);
/* The two clone questions that follow php's HANDLER inheritance rather than the
 * class's own row: a user subclass of an uncloneable class is uncloneable
 * (`class M extends IteratorIterator {}` refuses `clone $m` with M's name), and
 * a subclass of a class with a native clone hook clones through that hook. */
PH7_PRIVATE int PH7_ClassIsUncloneable(ph7_class *pClass);
PH7_PRIVATE const char * PH7_ClassCloneRefusal(ph7_class_instance *pSrc,const char **pzExc);
PH7_PRIVATE sxi32 PH7_ClassInstanceCmp(ph7_class_instance *pLeft,ph7_class_instance *pRight,int bStrict,int iNest);
PH7_PRIVATE void  PH7_ClassInstanceUnref(ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_ClassInstanceCallDestructor(ph7_class_instance *pThis);
PH7_PRIVATE void PH7_ClassInstanceCtorFailed(ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_ClassInstanceDump(SyBlob *pOut,ph7_class_instance *pThis,int ShowType,int nTab,int nDepth);
PH7_PRIVATE int PH7_UnmangleAttrName(const char *zKey,sxu32 nKey,SyString *pClass,SyString *pName);
PH7_PRIVATE SyHashEntry * PH7_ClassInstanceAttrEntry(ph7_class_instance *pThis,const char *zName,sxu32 nName);
PH7_PRIVATE const SyString * PH7_ClassAttrStorageName(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE void PH7_ClassNotePrivateName(ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE ph7_class_attr * PH7_ClassScopedAttribute(ph7_vm *pVm,ph7_class *pClass,const char *zName,sxu32 nName);
PH7_PRIVATE SyHashEntry * PH7_ClassInstanceScopedAttrEntry(ph7_vm *pVm,ph7_class_instance *pThis,const char *zName,sxu32 nName,sxu32 nHash);
PH7_PRIVATE int PH7_ClassInstanceAttrShadowed(ph7_vm *pVm,ph7_class_instance *pThis,SyHashEntry *pEntry);
PH7_PRIVATE sxi32 PH7_ClassInstanceCallMagicMethod(ph7_vm *pVm,ph7_class *pClass,ph7_class_instance *pThis,const char *zMethod,
	sxu32 nByte,const SyString *pAttrName,ph7_value *pResult);
PH7_PRIVATE ph7_value * PH7_ClassInstanceExtractAttrValue(ph7_class_instance *pThis,VmClassAttr *pAttr);
PH7_PRIVATE void PH7_ClassInstanceAttrKey(ph7_class_instance *pThis,VmClassAttr *pAttr,ph7_value *pKey);
PH7_PRIVATE int PH7_ClassInstanceAttrPresented(VmClassAttr *pAttr);
PH7_PRIVATE void PH7_ClassInstanceIterOpen(ph7_class_instance *pThis,PH7_AttrIter *pIter);
PH7_PRIVATE SyHashEntry * PH7_ClassInstanceIterNext(PH7_AttrIter *pIter);
PH7_PRIVATE void PH7_ClassInstanceIterClose(ph7_class_instance *pThis,PH7_AttrIter *pIter);
PH7_PRIVATE void PH7_ClassInstanceDeleteAttrEntry(ph7_class_instance *pThis,SyHashEntry *pEntry);
/* php 8.4 lazy ghosts (oo.c) */
#define PH7_LAZY_SKIP_SERIALIZE 8 /* ReflectionClass::SKIP_INITIALIZATION_ON_SERIALIZE */
PH7_PRIVATE sxi32 PH7_ClassInstanceMakeLazyGhost(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value *pInit,sxi32 iOptions,
	ph7_class *pScope);
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyInit(ph7_vm *pVm,ph7_class_instance *pThis,int bCallInit);
PH7_PRIVATE sxi32 PH7_ClassInstanceMakeLazyProxy(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value *pInit,sxi32 iOptions,
	ph7_class *pScope);
PH7_PRIVATE ph7_class_instance * PH7_ClassInstanceLazyTarget(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyThrow(ph7_vm *pVm,ph7_context *pCtx);
PH7_PRIVATE ph7_class_instance * PH7_ClassInstanceLazyCloneProxy(ph7_vm *pVm,ph7_class_instance *pSrc);
PH7_PRIVATE int PH7_ClassInstanceLazyEdges(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value **apOut);
PH7_PRIVATE void PH7_ClassInstanceLazyDrop(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE void PH7_ClassInstanceLazySkip(ph7_vm *pVm,ph7_class_instance *pThis,VmClassAttr *pSlot,int bKeepValue);
PH7_PRIVATE ph7_value * PH7_ClassInstanceLazyInitializer(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyTouch(ph7_vm *pVm,ph7_context *pCtx,ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_ClassInstanceResetToDefaults(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class *pScope);
PH7_PRIVATE int PH7_ClassInstanceLazyIniting(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE int PH7_VmGuardedObjectByCopy(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE int PH7_VmPropertyRefusesReference(ph7_vm *pVm,VmClassAttr *pVmAttr);
PH7_PRIVATE int VmIncDecTypedCheck(ph7_vm *pVm,sxu32 nIdx);
PH7_PRIVATE void PH7_ClassInstanceLazySkipDone(ph7_vm *pVm,ph7_class_instance *pThis,VmClassAttr *pSlot,int bFailed);
PH7_PRIVATE sxi32 PH7_ClassInstanceLazyOptions(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE void PH7_ClassInstanceLazyForget(ph7_vm *pVm,ph7_class_instance *pThis);
PH7_PRIVATE void PH7_ClassInstanceAttrAppended(ph7_class_instance *pThis,SyHashEntry *pEntry);
PH7_PRIVATE sxi32 PH7_VmHookGetAttrRef(ph7_class_instance *pThis,VmClassAttr *pVmAttr,ph7_value *pOut,sxu32 *pnRef);
PH7_PRIVATE sxi32 PH7_VmHookGetAttrValue(ph7_class_instance *pThis,VmClassAttr *pVmAttr,ph7_value *pOut);
PH7_PRIVATE sxi32 PH7_VmHookSetAttrValue(ph7_class_instance *pThis,ph7_class_attr *pAttr,ph7_value *pValue);
PH7_PRIVATE void PH7_MemObjPrintRInline(SyBlob *pOut,ph7_value *pObj);
PH7_PRIVATE ph7_value * PH7_EnumCaseNameValue(ph7_class_instance *pThis);
PH7_PRIVATE ph7_value * PH7_EnumCaseBackingValueOf(ph7_class_instance *pThis);
PH7_PRIVATE sxi32 PH7_ClassInstanceToHashmap(ph7_class_instance *pThis,ph7_hashmap *pMap);
PH7_PRIVATE sxi32 PH7_ClassInstanceToHashmapRaw(ph7_class_instance *pThis,ph7_hashmap *pMap);
PH7_PRIVATE int PH7_ClassAttrIsRef(ph7_class_instance *pThis,VmClassAttr *pVmAttr);
PH7_PRIVATE sxi32 PH7_ClassInstanceOwnPropsToHashmap(ph7_class_instance *pThis,ph7_hashmap *pMap);
PH7_PRIVATE int PH7_ClassAttrUninitialized(VmClassAttr *pVmAttr);
PH7_PRIVATE int PH7_ClassAttrUninitializedForRead(VmClassAttr *pVmAttr);
PH7_PRIVATE sxi32 PH7_ClassInstanceWalk(ph7_class_instance *pThis,
	int (*xWalk)(const char *,ph7_value *,void *),void *pUserData);
PH7_PRIVATE ph7_value * PH7_ClassInstanceFetchAttr(ph7_class_instance *pThis,const SyString *pName);
PH7_PRIVATE int PH7_VmDimFetchWritable(ph7_class *pClass);
PH7_PRIVATE sxu32 PH7_SplDimElemSlot(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value *pKey,int bCreate);
PH7_PRIVATE int PH7_SplDimBindRef(ph7_vm *pVm,ph7_class_instance *pThis,ph7_value *pKey,sxu32 nRefIdx);
PH7_PRIVATE const char * PH7_SplAppendRefusal(ph7_vm *pVm,ph7_class_instance *pInst,const char *zMethod);
PH7_PRIVATE void PH7_WeakMapForgetCell(ph7_vm *pVm,VmWeakCell *pCell,sxi64 iId);
PH7_PRIVATE void PH7_SplDirVmRelease(ph7_vm *pVm);
PH7_PRIVATE void PH7_SplDirClose(ph7_vm *pVm,ph7_class_instance *pThis);
/* Called from the VM's reset and release paths, which every build has: the
 * tiny one answers them with the stubs at the tail of vm_phar.c. */
PH7_PRIVATE void PH7_PharVmReset(ph7_vm *pVm);
PH7_PRIVATE void PH7_PharVmRelease(ph7_vm *pVm);
PH7_PRIVATE void PH7_VmOverloadedElemNotice(ph7_vm *pVm,ph7_class *pClass,ph7_value *pVal);
PH7_PRIVATE void PH7_VmOverloadedPropNotice(ph7_vm *pVm,ph7_class *pClass,const SyString *pName,ph7_value *pVal);
PH7_PRIVATE ph7_class_instance * PH7_ContextThis(ph7_context *pCtx);
PH7_PRIVATE ph7_class * PH7_ContextCalledClass(ph7_context *pCtx);
PH7_PRIVATE ph7_value * PH7_ContextThisValue(ph7_context *pCtx);
/* vfs.c */
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE int PH7_StreamIsUrlWrapper(const ph7_io_stream *pStream);
PH7_PRIVATE void * PH7_StreamOpenHandle(ph7_vm *pVm,const ph7_io_stream *pStream,const char *zFile,
	int iFlags,int use_include,ph7_value *pResource,int bPushInclude,int *pNew,const char *zCaller);
PH7_PRIVATE sxi32 PH7_StreamReadForInclude(void *pHandle,const ph7_io_stream *pStream,SyBlob *pOut);
PH7_PRIVATE void PH7_StreamForZend(void *pHandle,const ph7_io_stream *pStream);
PH7_PRIVATE sxi32 PH7_StreamReadWholeFile(void *pHandle,const ph7_io_stream *pStream,SyBlob *pOut);
PH7_PRIVATE int PH7_VfsAppendFile(ph7_context *pCtx,const char *zFile,const void *pData,int nLen);
PH7_PRIVATE void PH7_StreamCloseHandle(const ph7_io_stream *pStream,void *pHandle);
PH7_PRIVATE ph7_int64 PH7_StreamRead(io_private *pDev,void *pBuf,ph7_int64 nLen);
PH7_PRIVATE ph7_int64 PH7_StreamWrite(io_private *pDev,const void *pData,ph7_int64 nLen);
PH7_PRIVATE void PH7_StreamFlushWriteChain(io_private *pDev);
PH7_PRIVATE void PH7_StreamWriteFilterTail(io_private *pDev,const void *pData,sxu32 nData);
PH7_PRIVATE int PH7_StreamModeIsValid(const char *zMode,int nLen,int *piFlags);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
PH7_PRIVATE const char * PH7_ExtractDirName(const char *zPath,int nByte,int *pLen);
PH7_PRIVATE const char * PH7_ExtractBaseName(const char *zPath,int nByte,int *pLen);
PH7_PRIVATE sxi32 PH7_RegisterIORoutine(ph7_vm *pVm);
/* vfs_stream.c / vfs_io_driver.c function prototypes (referenced from the
 * registration tables in vfs.c's PH7_RegisterIORoutine) */
#ifndef PH7_DISABLE_DISK_IO
PH7_PRIVATE int PH7_builtin_closedir(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_copy(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_escapeshellarg(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_exec(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_escapeshellcmd(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fclose(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_feof(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fflush(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fsync(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fgetc(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fgetcsv(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fgets(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_get_line(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_file_get_contents(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_get_meta_tags(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_file_put_contents(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_flock(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fopen(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fpassthru(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fprintf(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fputcsv(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fread(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fseek(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fsockopen(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_server(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_accept(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_get_name(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_select(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_pair(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_inet_pton(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_inet_ntop(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_gethostname(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getprotobyname(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getprotobynumber(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getservbyname(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_gethostbyaddr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_gethostbyname(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_gethostbynamel(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_checkdnsrr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getmxrr(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_dns_get_record(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE void PH7_RegisterDnsConstants(ph7_vm *pVm);
PH7_PRIVATE int PH7_builtin_net_get_interfaces(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_getservbyport(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_shutdown(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_recvfrom(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_sendto(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fstat(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ftell(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_ftruncate(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_fwrite(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_md5_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_opendir(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_dir(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_parse_ini_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_passthru(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_pclose(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_popen(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_mail(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE sxi32 PH7_MailBuildHeaders(ph7_context *pCtx,ph7_value *pArr,SyBlob *pOut);
PH7_PRIVATE void PH7_MailCleanField(const char *z,sxu32 n,SyBlob *pOut);
PH7_PRIVATE void PH7_MailExtraParams(ph7_vm *pVm,const char *z,int n,SyBlob *pOut);
PH7_PRIVATE int PH7_MailDeliver(ph7_context *pCtx,const char *zTo,const char *zSubject,
	const char *zMessage,int nMessage,SyBlob *pHdr,const char *zExtra,sxu32 nExtra);
PH7_PRIVATE int PH7_builtin_proc_close(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_proc_get_status(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_proc_nice(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_proc_open(ph7_context *pCtx,int nArg,ph7_value **apArg);
#ifdef __UNIXES__
/* proc_open()'s 'pty' descriptor: both sides of a fresh pseudoterminal (builtin_posix.c). */
PH7_PRIVATE int PH7_ProcOpenPty(int *pMaster,int *pSlave);
#endif
PH7_PRIVATE int PH7_builtin_proc_terminate(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_readdir(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_readfile(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_rewind(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_rewinddir(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_sha1_file(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_shell_exec(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_system(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_create(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_get_options(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_set_option(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_set_options(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_get_params(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_set_params(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_get_default(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_context_set_default(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_get_contents(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_get_meta_data(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_set_blocking(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_set_timeout(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_set_chunk_size(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_set_read_buffer(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_set_write_buffer(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_supports_lock(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_is_local(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_copy_to_stream(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_socket_enable_crypto(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_get_transports(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_get_wrappers(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_isatty(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_wrapper_register(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_StreamUserUrlStat(ph7_context *pCtx,const char *zPath,int iFlags,ph7_int64 *aVal);
PH7_PRIVATE int PH7_StreamUserUrlStatForInclude(ph7_context *pCtx,const char *zPath,int iFlags,ph7_int64 *aVal);
PH7_PRIVATE void PH7_StreamUserCast(ph7_context *pCtx,const ph7_io_stream *pStream,void *pHandle);
PH7_PRIVATE int PH7_StreamUserPathOp(ph7_context *pCtx,const char *zPath,const char *zMethod,void *pStreamCtx,ph7_value **apExtra,int nExtra,int *pbAnswer);
PH7_PRIVATE void PH7_StreamArmOpenMode(ph7_vm *pVm,const char *zMode,int nMode);
/* php's whole-string, case-sensitive question about a php://memory or php://temp
 * mode: does it hold a `w`, an `a` or a `+` anywhere (writable), and does it hold
 * an `a` (append)? Both the device's write permission and the mode it REPORTS
 * come from this one answer. */
PH7_PRIVATE int PH7_PhpStreamStdSync(const ph7_io_stream *pStream,void *pHandle);
PH7_PRIVATE void PH7_PhpMemoryMode(const char *zMode,int nMode,int *pbWrite,int *pbAppend);
PH7_PRIVATE int PH7_StreamUserDirReason(ph7_vm *pVm,const ph7_io_stream *pStream,char *zBuf,int nBuf);
PH7_PRIVATE int PH7_VfsUserStatFields(ph7_context *pCtx,const char *zPath,int eAsk,ph7_int64 *aVal);
PH7_PRIVATE void PH7_VfsUserStatResult(ph7_context *pCtx,int eAsk,const ph7_int64 *aVal);
PH7_PRIVATE void PH7_VfsStatAccessMasks(ph7_context *pCtx,ph7_int64 nUid,ph7_int64 nGid,int *pR,int *pW,int *pX);
PH7_PRIVATE int PH7_builtin_stream_wrapper_unregister(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_wrapper_restore(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_filter_append(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_filter_prepend(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_filter_remove(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_stream_get_filters(ph7_context *pCtx,int nArg,ph7_value **apArg);
PH7_PRIVATE int PH7_builtin_vfprintf(ph7_context *pCtx,int nArg,ph7_value **apArg);
#endif /* PH7_DISABLE_DISK_IO */
PH7_PRIVATE const ph7_vfs * PH7_ExportBuiltinVfs(void);
PH7_PRIVATE void PH7_VfsSleepMicro(const ph7_vfs *pVfs,sxu64 nMicro);
PH7_PRIVATE const char * PH7_VfsResourceType(void *pResource);
PH7_PRIVATE int PH7_VfsResourceIsClosed(void *pResource);
PH7_PRIVATE void * PH7_ExportStdin(ph7_vm *pVm);
PH7_PRIVATE void * PH7_ExportStdout(ph7_vm *pVm);
PH7_PRIVATE void * PH7_ExportStderr(ph7_vm *pVm);
/* lib.c function prototypes */
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE sxi32 SyBinToHexConsumer(const void *pIn,sxu32 nLen,ProcConsumer xConsumer,void *pConsumerData);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
#ifndef PH7_DISABLE_BUILTIN_FUNC
#ifndef PH7_DISABLE_HASH_FUNC
PH7_PRIVATE sxu32 SyCrc32(const void *pSrc,sxu32 nLen);
PH7_PRIVATE void MD5Update(MD5Context *ctx, const unsigned char *buf, unsigned int len);
PH7_PRIVATE void MD5Final(unsigned char digest[16], MD5Context *ctx);
PH7_PRIVATE sxi32 MD5Init(MD5Context *pCtx);
PH7_PRIVATE sxi32 SyMD5Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[16]);
PH7_PRIVATE void SHA1Init(SHA1Context *context);
PH7_PRIVATE void SHA1Update(SHA1Context *context,const unsigned char *data,unsigned int len);
PH7_PRIVATE void SHA1Final(SHA1Context *context, unsigned char digest[20]);
PH7_PRIVATE sxi32 SySha1Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[20]);
#endif
#endif /* PH7_DISABLE_BUILTIN_FUNC */
PH7_PRIVATE sxi32 SyRandomness(SyPRNGCtx *pCtx,void *pBuf,sxu32 nLen);
PH7_PRIVATE sxi32 SyRandomnessInit(SyPRNGCtx *pCtx,ProcRandomSeed xSeed,void *pUserData);
PH7_PRIVATE sxu32 SyBufferFormat(char *zBuf,sxu32 nLen,const char *zFormat,...);
PH7_PRIVATE sxu32 SyBlobFormatAp(SyBlob *pBlob,const char *zFormat,va_list ap);
PH7_PRIVATE sxu32 SyBlobFormat(SyBlob *pBlob,const char *zFormat,...);
PH7_PRIVATE sxi32 SyProcFormat(ProcConsumer xConsumer,void *pData,const char *zFormat,...);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE const char *SyTimeGetMonth(sxi32 iMonth);
PH7_PRIVATE const char *SyTimeGetDay(sxi32 iDay);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
PH7_PRIVATE sxi32 SyUriDecode(const char *zSrc,sxu32 nLen,ProcConsumer xConsumer,void *pUserData,int bPlus);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE sxi32 SyUriEncode(const char *zSrc,sxu32 nLen,ProcConsumer xConsumer,void *pUserData);
PH7_PRIVATE sxi32 SyUriEncodeRaw(const char *zSrc,sxu32 nLen,ProcConsumer xConsumer,void *pUserData);
#endif
PH7_PRIVATE sxi32 SyLexRelease(SyLex *pLex);
PH7_PRIVATE sxi32 SyLexTokenizeInput(SyLex *pLex,const char *zInput,sxu32 nLen,void *pCtxData,ProcSort xSort,ProcCmp xCmp);
PH7_PRIVATE sxi32 SyLexInit(SyLex *pLex,SySet *pSet,ProcTokenizer xTokenizer,void *pUserData);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE sxi32 SyBase64Decode(const char *zB64,sxu32 nLen,ProcConsumer xConsumer,void *pUserData);
PH7_PRIVATE sxi32 SyBase64Encode(const char *zSrc,sxu32 nLen,ProcConsumer xConsumer,void *pUserData);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
PH7_PRIVATE sxi32 SyStrToReal(const char *zSrc,sxu32 nLen,void *pOutVal,const char **zRest);
PH7_PRIVATE sxi32 SyBinaryStrToInt64(const char *zSrc,sxu32 nLen,void *pOutVal,const char **zRest);
PH7_PRIVATE sxi32 SyOctalStrToInt64(const char *zSrc,sxu32 nLen,void *pOutVal,const char **zRest);
PH7_PRIVATE sxi32 SyHexStrToInt64(const char *zSrc,sxu32 nLen,void *pOutVal,const char **zRest);
PH7_PRIVATE sxi32 SyHexToint(sxi32 c);
PH7_PRIVATE sxi32 SyStrToInt64(const char *zSrc,sxu32 nLen,void *pOutVal,const char **zRest);
PH7_PRIVATE sxi32 SyStrToInt32(const char *zSrc,sxu32 nLen,void *pOutVal,const char **zRest);
PH7_PRIVATE sxi32 SyStrIsNumeric(const char *zSrc,sxu32 nLen,sxu8 *pReal,const char **pzTail);
PH7_PRIVATE SyHashEntry *SyHashLastEntry(SyHash *pHash);
PH7_PRIVATE sxi32 SyHashInsert(SyHash *pHash,const void *pKey,sxu32 nKeyLen,void *pUserData);
PH7_PRIVATE sxi32 SyHashInsertTail(SyHash *pHash,const void *pKey,sxu32 nKeyLen,void *pUserData);
PH7_PRIVATE sxi32 SyHashForEach(SyHash *pHash,sxi32(*xStep)(SyHashEntry *,void *),void *pUserData);
PH7_PRIVATE SyHashEntry *SyHashGetNextEntry(SyHash *pHash);
PH7_PRIVATE sxi32 SyHashResetLoopCursor(SyHash *pHash);
PH7_PRIVATE sxi32 SyHashDeleteEntry2(SyHashEntry *pEntry);
PH7_PRIVATE sxi32 SyHashDeleteEntry(SyHash *pHash,const void *pKey,sxu32 nKeyLen,void **ppUserData);
PH7_PRIVATE SyHashEntry *SyHashGet(SyHash *pHash,const void *pKey,sxu32 nKeyLen);
PH7_PRIVATE sxu32 SyHashKey(SyHash *pHash,const void *pKey,sxu32 nKeyLen);
PH7_PRIVATE SyHashEntry *SyHashGetHashed(SyHash *pHash,const void *pKey,sxu32 nKeyLen,sxu32 nHash);
PH7_PRIVATE sxi32 SyHashRelease(SyHash *pHash);
PH7_PRIVATE sxi32 SyHashInitSized(SyHash *pHash,SyMemBackend *pAllocator,ProcHash xHash,ProcCmp xCmp,sxu32 nBucket);
PH7_PRIVATE sxi32 SyHashInit(SyHash *pHash,SyMemBackend *pAllocator,ProcHash xHash,ProcCmp xCmp);
PH7_PRIVATE sxu32 SyStrHash(const void *pSrc,sxu32 nLen);
PH7_PRIVATE sxu32 SyBinHash(const void *pSrc,sxu32 nLen);
PH7_PRIVATE sxu32 Systrcpy(char *zDest,sxu32 nDestLen,const char *zSrc,sxu32 nLen);
PH7_PRIVATE void *SySetAt(SySet *pSet,sxu32 nIdx);
PH7_PRIVATE void *SySetPop(SySet *pSet);
PH7_PRIVATE void *SySetPeek(SySet *pSet);
PH7_PRIVATE sxi32 SySetRelease(SySet *pSet);
PH7_PRIVATE sxi32 SySetReset(SySet *pSet);
PH7_PRIVATE sxi32 SySetResetCursor(SySet *pSet);
PH7_PRIVATE sxi32 SySetGetNextEntry(SySet *pSet,void **ppEntry);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE void * SySetPeekCurrentEntry(SySet *pSet);
#endif /* PH7_DISABLE_BUILTIN_FUNC */
PH7_PRIVATE sxi32 SySetTruncate(SySet *pSet,sxu32 nNewSize);
PH7_PRIVATE sxi32 SySetAlloc(SySet *pSet,sxi32 nItem);
PH7_PRIVATE sxi32 SySetPut(SySet *pSet,const void *pItem);
PH7_PRIVATE sxi32 SySetInit(SySet *pSet,SyMemBackend *pAllocator,sxu32 ElemSize);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE sxi32 SyBlobSearch(const void *pBlob,sxu32 nLen,const void *pPattern,sxu32 pLen,sxu32 *pOfft);
#endif
PH7_PRIVATE sxi32 SyBlobRelease(SyBlob *pBlob);
PH7_PRIVATE sxi32 SyBlobReset(SyBlob *pBlob);
PH7_PRIVATE sxi32 SyBlobCmp(SyBlob *pLeft,SyBlob *pRight);
PH7_PRIVATE sxi32 SyBlobDup(SyBlob *pSrc,SyBlob *pDest);
PH7_PRIVATE sxi32 SyBlobNullAppend(SyBlob *pBlob);
PH7_PRIVATE sxi32 SyBlobAppend(SyBlob *pBlob,const void *pData,sxu32 nSize);
PH7_PRIVATE sxi32 SyBlobReadOnly(SyBlob *pBlob,const void *pData,sxu32 nByte);
PH7_PRIVATE sxi32 SyBlobInit(SyBlob *pBlob,SyMemBackend *pAllocator);
PH7_PRIVATE sxi32 SyBlobInitFromBuf(SyBlob *pBlob,void *pBuffer,sxu32 nSize);
PH7_PRIVATE char *SyMemBackendStrDup(SyMemBackend *pBackend,const char *zSrc,sxu32 nSize);
PH7_PRIVATE void *SyMemBackendDup(SyMemBackend *pBackend,const void *pSrc,sxu32 nSize);
PH7_PRIVATE sxi32 SyMemBackendRelease(SyMemBackend *pBackend);
PH7_PRIVATE sxi32 SyMemBackendInitFromOthers(SyMemBackend *pBackend,const SyMemMethods *pMethods,ProcMemError xMemErr,void *pUserData);
PH7_PRIVATE sxi32 SyMemBackendInit(SyMemBackend *pBackend,ProcMemError xMemErr,void *pUserData);
PH7_PRIVATE sxi32 SyMemBackendInitFromParent(SyMemBackend *pBackend,SyMemBackend *pParent);
#if 0
/* Not used in the current release of the PH7 engine */
PH7_PRIVATE void *SyMemBackendPoolRealloc(SyMemBackend *pBackend,void *pOld,sxu32 nByte);
#endif
PH7_PRIVATE sxi32 SyMemBackendPoolFree(SyMemBackend *pBackend,void *pChunk);
PH7_PRIVATE void *SyMemBackendPoolAlloc(SyMemBackend *pBackend,sxu32 nByte);
PH7_PRIVATE sxi32 SyMemBackendFree(SyMemBackend *pBackend,void *pChunk);
PH7_PRIVATE void *SyMemBackendRealloc(SyMemBackend *pBackend,void *pOld,sxu32 nByte);
PH7_PRIVATE void *SyMemBackendAlloc(SyMemBackend *pBackend,sxu32 nByte);
#if defined(PH7_ENABLE_THREADS)
PH7_PRIVATE sxi32 SyMemBackendMakeThreadSafe(SyMemBackend *pBackend,const SyMutexMethods *pMethods);
PH7_PRIVATE sxi32 SyMemBackendDisbaleMutexing(SyMemBackend *pBackend);
#endif
PH7_PRIVATE sxu32 SyMemcpy(const void *pSrc,void *pDest,sxu32 nLen);
PH7_PRIVATE sxi32 SyMemcmp(const void *pB1,const void *pB2,sxu32 nSize);
PH7_PRIVATE void SyZero(void *pSrc,sxu32 nSize);
PH7_PRIVATE sxi32 SyStrnicmp(const char *zLeft,const char *zRight,sxu32 SLen);
PH7_PRIVATE sxi32 SyStrnmicmp(const void *pLeft, const void *pRight,sxu32 SLen);
/* used by hashmap.c's key sorting — must stay visible in the tiny build */
PH7_PRIVATE sxi32 SyStrncmp(const char *zLeft,const char *zRight,sxu32 nLen);
PH7_PRIVATE sxi32 SyByteListFind(const char *zSrc,sxu32 nLen,const char *zList,sxu32 *pFirstPos);
#ifndef PH7_DISABLE_BUILTIN_FUNC
PH7_PRIVATE sxi32 SyByteFind2(const char *zStr,sxu32 nLen,sxi32 c,sxu32 *pPos);
#endif
PH7_PRIVATE sxi32 SyByteFind(const char *zStr,sxu32 nLen,sxi32 c,sxu32 *pPos);
PH7_PRIVATE sxu32 SyStrlen(const char *zSrc);
#if defined(PH7_ENABLE_THREADS)
PH7_PRIVATE const SyMutexMethods *SyMutexExportMethods(void);
PH7_PRIVATE sxi32 SyMemBackendMakeThreadSafe(SyMemBackend *pBackend,const SyMutexMethods *pMethods);
PH7_PRIVATE sxi32 SyMemBackendDisbaleMutexing(SyMemBackend *pBackend);
#endif
#endif /* __PH7INT_H__ */
