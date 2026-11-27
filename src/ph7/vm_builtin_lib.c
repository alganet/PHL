/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * The embedded PHP source of the core built-in class library (Exception and
 * friends, ArrayAccess/Countable/..., Closure, Fiber, Generator shells),
 * compiled at VM init by PH7_VmInstallBuiltinLib() — the bootstrap step
 * PH7_VmInit runs right after the code generator comes up. Split from vm.c
 * so the chunk string and its sizeof stay in one translation unit (the
 * vm_builtin_reflection_lib.c pattern).
 */
/* The eleven core INTERFACES and the whole Exception/Error family are declared
 * entirely from C (VmInstallCoreInterfaces / VmInstallExceptions below) -- they
 * have no presence in this chunk at all. A chunk cannot express what php declares
 * on them: a TENTATIVE return type (php marks nearly every interface method),
 * Throwable's `extends Stringable`, the exception family's FINAL getters and
 * private __clone, or a typed slot with no default (Error::$line). */
#define PH7_BUILTIN_LIB \
	/* Fiber and Generator are declared ENTIRELY from C — class, private slots and
	 * every method — by PH7_VmInstallFiberNative / PH7_VmInstallGeneratorNative.
	 * They are the first two builtin classes with no presence in this chunk at all.
	 * Generator's `implements Iterator` is attached there too, and has to be: it is
	 * applied AFTER its methods exist, because PH7_ClassImplement installs an
	 * ABSTRACT stub for every interface method a class does not already declare. */\
	/* Closure is declared ENTIRELY in C by PH7_VmInstallClosureNative() (vm_exec_ctx.c):
	 * class, the three engine slots (hidden, as php presents no property) and all five
	 * methods. It cannot live here — a chunk-declared property is on every presentation
	 * surface, and `call()` in PHP leaked get_class()'s own TypeError text. */\
	/* stdClass is empty (PHP-exact): holds only dynamic (runtime-added) properties. */\
	"function scandir(string $directory,int $sorting_order = SCANDIR_SORT_ASCENDING, $context = null): array|false"\
    "{"\
	"  /* php's Z_PARAM_PATH refusal, spelled here because this builtin is prelude PHP:"\
	"     the C screen (VmBuiltinPathMask) reaches host builtins only, so without this"\
	"     the NUL reached opendir() and the ValueError named opendir(), not scandir(). */"\
	"  if( strpos($directory, chr(0)) !== false ){"\
	"    throw new ValueError('scandir(): Argument #1 ($directory) must not contain any null bytes');"\
	"  }"\
	"  /* ... and its own for an EMPTY one: the stream layer's `Path must not be"\
	"     empty` is what the file openers raise, not this. */"\
	"  if( $directory === '' ){"\
	"    throw new ValueError('scandir(): Argument #1 ($directory) must not be empty');"\
	"  }"\
	"  /* php's `?resource $context` refusal, spelled here for the same reason the"\
	"     NUL check above is: forwarding an invalid one to opendir() would name"\
	"     opendir() in a message php raises against scandir(). */"\
	"  if( $context !== null ){"\
	"    if( !is_resource($context) ){"\
	"      throw new TypeError('scandir(): Argument #3 ($context) must be of type resource or null, '"\
	"        . get_debug_type($context) . ' given');"\
	"    }"\
	"    if( get_resource_type($context) !== 'stream-context' ){"\
	"      throw new TypeError('scandir(): supplied resource is not a valid Stream-Context resource');"\
	"    }"\
	"  }"\
	"  $aDir = array();"\
	"  /* php hands the context straight to the open it performs; dropping it here"\
	"     was the same unread argument every C opener had. */"\
	"  $pHandle = opendir($directory, $context);"\
	"  /* === and not ==: a loose test converts the handle in place, which loses"\
	"     one holder's count, so every directory scandir() opened was kept. */"\
	"  if( $pHandle === FALSE ){ return FALSE; }"\
	"  while(FALSE !== ($pEntry = readdir($pHandle)) ){"\
	"      $aDir[] = $pEntry;"\
	"   }"\
	"  closedir($pHandle);"\
	"  /* php's rule is a two-way split, not a three-value enum: SORT_NONE leaves the"\
	"     order alone and EVERY other value sorts -- ascending only for the exact"\
	"     SORT_ASCENDING, descending otherwise. PHL left an unknown value UNSORTED,"\
	"     which reads as SORT_NONE."\
	"     The comparison is php_stream_dirent_alphasort's strcoll(), which in the C"\
	"     locale php runs in is a BYTE compare -- so SORT_STRING, not the default"\
	"     SORT_REGULAR. Sorting by VALUE ordered numeric names numerically, which is"\
	"     a different listing: `9` came before `10`, and `00` before `0`. */"\
	"  if( $sorting_order != SCANDIR_SORT_NONE ){"\
	"      if( $sorting_order == SCANDIR_SORT_ASCENDING ){ sort($aDir,SORT_STRING); }"\
	"      else { rsort($aDir,SORT_STRING); }"\
	"  }"\
	"  return $aDir;"\
	"}"\
   /* A builtin written here is INTERNAL to php, and php declares every one of
    * these parameters. The declaration is not decoration: it is the ZPP screen,
    * so an untyped $num CAST what php refuses -- is_nan('abc') answered false
    * where php raises a TypeError, and each of the manual casts these bodies
    * opened with was hiding exactly that. The return types are php's too; they
    * are what ReflectionFunction prints. */\
   "function is_nan(float $num): bool { return $num != $num; }"\
   "function is_infinite(float $num): bool { return $num == INF || $num == -INF; }"\
   "function is_finite(float $num): bool { return !is_nan($num) && !is_infinite($num); }"\
   "/* Inverse of bin2hex() */"\
   "function hex2bin(string $string): string|false {"\
   "  $len = strlen($string);"\
   "  if( $len % 2 !== 0 ){"\
   "    trigger_error('hex2bin(): Hexadecimal input string must have an even length', E_USER_WARNING);"\
   "    return false;"\
   "  }"\
   "  $out = '';"\
   "  for( $i = 0 ; $i < $len ; $i += 2 ){"\
   "    $pair = substr($string, $i, 2);"\
   "    if( !ctype_xdigit($pair) ){"\
   "      trigger_error('hex2bin(): Input string must be hexadecimal string', E_USER_WARNING);"\
   "      return false;"\
   "    }"\
   "    $out = $out . chr(hexdec($pair));"\
   "  }"\
   "  return $out;"\
   "}"\
   "/* Division that never throws: INF/-INF/NAN like php. The two `float`"\
   " * declarations are php's own: they are what refuses a non-numeric string"\
   " * (an untyped $num1 cast to 0.0 and DIVIDED, so fdiv('abc',2) answered"\
   " * float(0)), and what ReflectionFunction prints. */"\
   "function fdiv(float $num1, float $num2): float {"\
   "  if( $num2 == 0.0 ){"\
   "    if( $num1 == 0.0 || is_nan($num1) ){ return NAN; }"\
   "    /* the zero's own sign counts, as IEEE division's does: 1 / -0.0 is -INF */"\
   "    return (($num1 > 0) !== ((string)$num2 === '-0')) ? INF : -INF;"\
   "  }"\
   "  return $num1 / $num2;"\
   "}"\
   "function checkdate(int $month, int $day, int $year): bool {"\
   "  if( $month < 1 || $month > 12 || $year < 1 || $year > 32767 || $day < 1 ){ return false; }"\
   "  $days = array(31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31);"\
   "  $max = $days[$month - 1];"\
   "  if( $month === 2 && ((($year % 4 === 0) && ($year % 100 !== 0)) || ($year % 400 === 0)) ){"\
   "    $max = 29;"\
   "  }"\
   "  return $day <= $max;"\
   "}"\
   "function is_iterable(mixed $value): bool { return is_array($value) || ($value instanceof Traversable); }"\
   "function is_countable(mixed $value): bool { return is_array($value) || ($value instanceof Countable); }"\
   "function array_count_values(array $array): array {"\
   "  $out = array();"\
   "  foreach( $array as $v ){"\
   "    if( !is_int($v) && !is_string($v) ){"\
   "      trigger_error('array_count_values(): Can only count string and integer values, entry skipped', E_USER_WARNING);"\
   "      continue;"\
   "    }"\
   "    if( isset($out[$v]) ){ $out[$v] = $out[$v] + 1; } else { $out[$v] = 1; }"\
   "  }"\
   "  return $out;"\
   "}"\
   "function array_change_key_case(array $array, int $case = CASE_LOWER): array {"\
   "  $out = array();"\
   "  foreach( $array as $k => $v ){"\
   "    if( is_string($k) ){ $k = ($case == CASE_LOWER) ? strtolower($k) : strtoupper($k); }"\
   "    $out[$k] = $v;"\
   "  }"\
   "  return $out;"\
   "}"\
   /* class_parents/class_implements/class_uses moved to C (vm_builtin_class.c):
    * as prelude wrappers they gated on class_exists(), so an interface, a trait
    * and an enum all answered FALSE where php answers a list; class_uses could
    * not reach the trait table at all and returned the empty set for every class;
    * and the E_WARNING php raises for a name nothing declares cannot be raised
    * from here at php's severity or against the CALLER's line. */\
   "function ip2long(string $ip): int|false {"\
   "  if( strpos($ip, \"\\0\") !== false ){ throw new ValueError('ip2long(): Argument #1 ($ip) must not contain any null bytes'); }"\
   "  $p = explode('.', $ip);"\
   "  if( count($p) !== 4 ){ return false; }"\
   "  $n = 0;"\
   "  foreach( $p as $o ){"\
   "    /* php asks inet_pton(), which refuses an octet with a leading zero */"\
   "    if( !ctype_digit($o) || (strlen($o) > 1 && $o[0] === '0') || (int)$o > 255 ){ return false; }"\
   "    $n = $n * 256 + (int)$o;"\
   "  }"\
   "  return $n;"\
   "}"\
   "function long2ip(int $ip): string {"\
   "  return (($ip >> 24) & 255) . '.' . (($ip >> 16) & 255) . '.' . (($ip >> 8) & 255) . '.' . ($ip & 255);"\
   "}"\
   "/* php 8.3 str_increment(): Perl-style alphanumeric increment. */"\
   "function str_increment(string $string): string {"\
   "  if( $string === '' ){ throw new ValueError('str_increment(): Argument #1 ($string) must not be empty'); }"\
   "  if( !ctype_alnum($string) ){ throw new ValueError('str_increment(): Argument #1 ($string) must be composed only of alphanumeric ASCII characters'); }"\
   "  for( $i = strlen($string) - 1 ; $i >= 0 ; $i-- ){"\
   "    $c = $string[$i];"\
   "    if( $c === 'z' ){ $string[$i] = 'a'; }"\
   "    elseif( $c === 'Z' ){ $string[$i] = 'A'; }"\
   "    elseif( $c === '9' ){ $string[$i] = '0'; }"\
   "    else { $string[$i] = chr(ord($c) + 1); return $string; }"\
   "  }"\
   "  $first = $string[0];"\
   "  if( $first === '0' ){ return '1' . $string; }"\
   "  if( $first === 'a' ){ return 'a' . $string; }"\
   "  return 'A' . $string;"\
   "}"\
   "/* php 8.3 str_decrement(): inverse of str_increment(); throws out of range"\
   " * at the bottom of the counting sequence -- and for ANY string that starts"\
   " * with '0' (\"0x1\", \"01\"), which php refuses before it decrements. */"\
   "function str_decrement(string $string): string {"\
   "  if( $string === '' ){ throw new ValueError('str_decrement(): Argument #1 ($string) must not be empty'); }"\
   "  if( !ctype_alnum($string) ){ throw new ValueError('str_decrement(): Argument #1 ($string) must be composed only of alphanumeric ASCII characters'); }"\
   "  if( $string[0] === '0' ){ throw new ValueError('str_decrement(): Argument #1 ($string) \"' . $string . '\" is out of decrement range'); }"\
   "  $orig = $string;"\
   "  $carry = true;"\
   "  for( $i = strlen($string) - 1 ; $carry && $i >= 0 ; $i-- ){"\
   "    $c = $string[$i];"\
   "    if( $c === 'a' ){ $string[$i] = 'z'; }"\
   "    elseif( $c === 'A' ){ $string[$i] = 'Z'; }"\
   "    elseif( $c === '0' ){ $string[$i] = '9'; }"\
   "    else { $string[$i] = chr(ord($c) - 1); $carry = false; }"\
   "  }"\
   "  if( $carry || ($string[0] === '0' && strlen($string) > 1) ){"\
   "    if( strlen($string) === 1 ){ throw new ValueError('str_decrement(): Argument #1 ($string) \"' . $orig . '\" is out of decrement range'); }"\
   "    return substr($string, 1);"\
   "  }"\
   "  return $string;"\
   "}"\
   /* fileperms/fileowner/filegroup/fileinode moved to C (vfs.c, VfsStatField):
    * as prelude wrappers over stat() three of them said nothing on a failed stat
    * and the fourth raised trigger_error, whose errno is E_USER_WARNING's 512 and
    * whose line is this chunk's rather than the caller's. */\
   /* clearstatcache() moved to C (vfs.c): the userland-wrapper half of php's stat
    * cache is kept now, and this drops it. A build with no disk IO keeps none and
    * declares the no-op below. */\
   /* mb_ucfirst/mb_lcfirst moved to C (builtin_mb.c): as prelude wrappers they
    * dropped $encoding, UPPER-cased where php title-cases ('ß' -> 'SS' for php's
    * 'Ss') and lowered a leading Σ with nothing after it, which is php's FINAL
    * sigma and not what a first character gets. */\
	/* fileowner/filegroup/fileinode: see the note beside fileperms above. */\
	""

/*
 * ---------------------------------------------------------------------------
 * The Exception / Error family, declared from C.
 *
 * php's two roots are one implementation twice over (its stub says
 * `@implementation-alias Exception::__construct` for every one of Error's
 * methods), so the bodies below are shared by both spec tables and the
 * ~20 subclasses are declaration-only rows.
 *
 * php's seven slots, in php's own declaration order. `string` is php's cache of
 * the __toString rendering -- unused by the engine but PRESENT on every
 * presentation surface, which is why it is declared here rather than skipped:
 * var_dump/print_r/(array)/serialize all show it, and PHL was one property short
 * of php on every exception ever printed.
 * ---------------------------------------------------------------------------
 */
#define EXC_MESSAGE  "message"
#define EXC_STRING   "string"
#define EXC_CODE     "code"
#define EXC_FILE     "file"
#define EXC_LINE     "line"
#define EXC_TRACE    "trace"
#define EXC_PREVIOUS "previous"
#define EXC_SEVERITY "severity"
/*
 * Answer a declared slot the way php's getter does. Three of the seven CONVERT
 * rather than copy — getMessage()/getFile() answer a string and getLine() an int,
 * whatever the slot holds — and that shows twice: a subclass assigning
 * `$this->message = 5` reads back "5", and a slot __wakeup has DROPPED reads as
 * "" rather than null. The other four are verbatim copies (getCode() of that same
 * subclass really is the int).
 */
#define EXC_READ_RAW 0
#define EXC_READ_STR 1
#define EXC_READ_INT 2
static int VmExcReadSlot(ph7_context *pCtx,const char *zSlot,int iAs)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pVal = pThis ? PH7_NativeAttr(pThis,zSlot) : 0;
	ph7_value sTmp, sHook;
	SyHashEntry *pEntry;
	PH7_MemObjInit(pCtx->pVm,&sHook);
	pEntry = pThis ? SyHashGet(&pThis->hAttr,(const void *)zSlot,SyStrlen(zSlot)) : 0;
	if( pEntry ){
		/* php's GET_PROPERTY is a property read: a subclass that redeclares the
		 * slot with a get hook answers through it */
		sxi32 rc = PH7_VmHookGetAttrValue(pThis,(VmClassAttr *)pEntry->pUserData,&sHook);
		if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
			PH7_MemObjRelease(&sHook);
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		if( rc == SXRET_OK ){
			pVal = &sHook;
		}
	}
	if( iAs == EXC_READ_RAW ){
		if( pVal ){
			ph7_result_value(pCtx,pVal);
		}else{
			ph7_result_null(pCtx);
		}
		PH7_MemObjRelease(&sHook);
		return PH7_OK;
	}
	/* Through a COPY: converting the slot would rewrite the exception's state. */
	PH7_MemObjInit(pCtx->pVm,&sTmp);
	if( pVal ){
		PH7_MemObjStore(pVal,&sTmp);
	}
	PH7_MemObjRelease(&sHook);
	if( iAs == EXC_READ_INT ){
		PH7_MemObjToInteger(&sTmp);
	}else{
		PH7_MemObjToString(&sTmp);
	}
	ph7_result_value(pCtx,&sTmp);
	PH7_MemObjRelease(&sTmp);
	return PH7_OK;
}
static int vm_builtin_Exception_getMessage(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmExcReadSlot(pCtx,EXC_MESSAGE,EXC_READ_STR);
}
static int vm_builtin_Exception_getCode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmExcReadSlot(pCtx,EXC_CODE,EXC_READ_RAW);
}
static int vm_builtin_Exception_getFile(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmExcReadSlot(pCtx,EXC_FILE,EXC_READ_STR);
}
static int vm_builtin_Exception_getLine(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmExcReadSlot(pCtx,EXC_LINE,EXC_READ_INT);
}
static int vm_builtin_Exception_getTrace(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmExcReadSlot(pCtx,EXC_TRACE,EXC_READ_RAW);
}
static int vm_builtin_Exception_getPrevious(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmExcReadSlot(pCtx,EXC_PREVIOUS,EXC_READ_RAW);
}
static int vm_builtin_ErrorException_getSeverity(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmExcReadSlot(pCtx,EXC_SEVERITY,EXC_READ_RAW);
}
/*
 * php's zend_update_property_num_checked: a subclass may redeclare one of these
 * slots as a HOOKED property, and then the constructor's write is an assignment --
 * the set hook runs (or a virtual one's read-only Error), and a throw from it ends
 * the constructor right there. Answers 1 when the write is done (or refused, the
 * throw parked on the boundary rail: the caller stops), 0 when no hook applies and
 * the caller writes the slot itself.
 */
static int VmExcHookedSet(ph7_vm *pVm,ph7_class_instance *pThis,const char *zSlot,
	ph7_value *pValue,int *pStop)
{
	ph7_class_attr *pAttr = PH7_ClassExtractAttribute(pThis->pClass,zSlot,(sxu32)SyStrlen(zSlot));
	sxi32 rc;
	*pStop = 0;
	if( pAttr == 0 || (pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_SET|PH7_CLASS_ATTR_HOOK_VIRTUAL)) == 0
	 || VmHookGuardHeld(pVm,(void *)pThis,pAttr) ){
		return 0;
	}
	rc = VmHookSetForCloneWith(pVm,pThis,pAttr,pValue);
	if( rc == SXERR_NOTFOUND ){
		return 0;
	}
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
		VmBoundaryPark(pVm,rc);
		*pStop = 1;
	}
	return 1;
}
static int VmExcSetInt(ph7_vm *pVm,ph7_class_instance *pThis,const char *zSlot,sxi64 iVal)
{
	ph7_value sVal;
	int bStop;
	PH7_MemObjInitFromInt(pVm,&sVal,iVal);
	if( !VmExcHookedSet(pVm,pThis,zSlot,&sVal,&bStop) ){
		PH7_NativeSetAttrInt(pVm,pThis,zSlot,iVal);
	}
	PH7_MemObjRelease(&sVal);
	return bStop;
}
static int VmExcSetStr(ph7_vm *pVm,ph7_class_instance *pThis,const char *zSlot,const char *zVal,int nVal)
{
	ph7_value sVal;
	int bStop;
	PH7_MemObjInit(pVm,&sVal);
	PH7_MemObjStringAppend(&sVal,zVal,(sxu32)nVal);
	if( !VmExcHookedSet(pVm,pThis,zSlot,&sVal,&bStop) ){
		PH7_NativeSetAttrStr(pVm,pThis,zSlot,zVal,nVal);
	}
	PH7_MemObjRelease(&sVal);
	return bStop;
}
/*
 * php's zend_update_exception_properties: each of the three is written only when
 * the caller actually supplied it — a message when the argument was PASSED (`""`
 * included), a code when it is NON-ZERO, a previous when it is an object. That is
 * not the same as writing the defaults: a subclass may redeclare
 * `protected $message = 'default'`, and php keeps it for `new Sub()`.
 * Answers 1 when a hooked write threw and the constructor must stop.
 */
static int VmExcInitProps(ph7_context *pCtx,ph7_class_instance *pThis,int nArg,
	ph7_value **apArg,int iPrev)
{
	if( nArg > 0 ){
		int nMsg = 0;
		const char *zMsg = ph7_value_to_string(apArg[0],&nMsg);
		if( VmExcSetStr(pCtx->pVm,pThis,EXC_MESSAGE,zMsg,nMsg) ){
			return 1;
		}
	}
	if( nArg > 1 ){
		ph7_value sCode;
		int bStop = 0;
		PH7_MemObjInit(pCtx->pVm,&sCode);
		PH7_MemObjStore(apArg[1],&sCode);
		PH7_MemObjToInteger(&sCode);
		if( sCode.x.iVal != 0 ){
			bStop = VmExcSetInt(pCtx->pVm,pThis,EXC_CODE,sCode.x.iVal);
		}
		PH7_MemObjRelease(&sCode);
		if( bStop ){
			return 1;
		}
	}
	/* php's `previous` is the LAST parameter of each constructor, and
	 * ErrorException's is #5 rather than #2. (It is Exception's private, so no
	 * subclass can hook it.) */
	if( nArg > iPrev && (apArg[iPrev]->iFlags & MEMOBJ_OBJ) && apArg[iPrev]->x.pOther ){
		PH7_NativeSetAttrObj(pCtx->pVm,pThis,EXC_PREVIOUS,
			(ph7_class_instance *)apArg[iPrev]->x.pOther);
	}
	return 0;
}
/* (for a native subclass whose own constructor lays the three out differently) */
PH7_PRIVATE int PH7_ExceptionInitProps(ph7_context *pCtx,ph7_class_instance *pThis,int nArg,
	ph7_value **apArg,int iPrev)
{
	return VmExcInitProps(pCtx,pThis,nArg,apArg,iPrev);
}
static int vm_builtin_Exception_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( pThis ){
		VmExcInitProps(pCtx,pThis,nArg,apArg,2);
	}
	return PH7_OK;
}
/*
 * ErrorException's own constructor: php's Exception three, then severity, then
 * the OPTIONAL file/line overrides. php's `?string $filename = null` /
 * `?int $line = null` mean "keep the creation site" — the chunk defaulted them to
 * __FILE__/__LINE__, which resolved against the EMBEDDED chunk and reported
 * `:MEMORY:` line 1 for every ErrorException that did not pass them. php's one
 * asymmetry: a filename WITHOUT a line resets the line to 0.
 */
/*
 * FiberError::__construct(): php declares its own, with no parameters, and all
 * it does is refuse -- only the engine makes a FiberError, and it does so
 * without calling any constructor (VmThrowInternalAp).
 */
static int vm_builtin_FiberError_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return PH7_VmThrowException(pCtx,"Error",
		"The \"FiberError\" class is reserved for internal use and cannot be manually instantiated");
}
static int vm_builtin_ErrorException_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( pThis == 0 ){
		return PH7_OK;
	}
	if( VmExcInitProps(pCtx,pThis,nArg,apArg,5) ){
		return PH7_OK;
	}
	/* php writes the severity every time, its default E_ERROR included */
	if( VmExcSetInt(pCtx->pVm,pThis,EXC_SEVERITY,nArg > 2 ? ph7_value_to_int64(apArg[2]) : 1) ){
		return PH7_OK;
	}
	if( nArg > 3 && !ph7_value_is_null(apArg[3]) ){
		int nFile = 0;
		const char *zFile = ph7_value_to_string(apArg[3],&nFile);
		if( VmExcSetStr(pCtx->pVm,pThis,EXC_FILE,zFile,nFile) ){
			return PH7_OK;
		}
	}
	if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
		(void)VmExcSetInt(pCtx->pVm,pThis,EXC_LINE,ph7_value_to_int64(apArg[4]));
	}else if( nArg > 3 && !ph7_value_is_null(apArg[3]) ){
		/* a filename without a line resets the line */
		(void)VmExcSetInt(pCtx->pVm,pThis,EXC_LINE,0);
	}
	return PH7_OK;
}
/*
 * php's private __clone. It has an empty body and is never reached: the class
 * carries php's own clone refusal (PH7_CLASS_NOCLONE, answered before any body
 * runs), which is what `clone $e` reports — "Trying to clone an uncloneable
 * object of class X", not a visibility error. Declaring it is still php-visible:
 * Reflection lists it, and `$e->__clone()` from inside the class works.
 */
static int vm_builtin_Exception_clone(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_null(pCtx);
	return PH7_OK;
}
/*
 * php's __wakeup: the two UNTYPED slots are the only ones a serialized payload
 * can lie about (the other five are typed and the store enforces them), so php
 * DROPS a message that is not a string and a code that is not an int rather than
 * letting a method read one.
 */
static void VmExcDropSlot(ph7_vm *pVm,ph7_class_instance *pThis,const char *zSlot)
{
	SyHashEntry *pEntry = SyHashGet(&pThis->hAttr,(const void *)zSlot,SyStrlen(zSlot));
	if( pEntry ){
		PH7_VmReleaseInstanceAttr(&(*pVm),(VmClassAttr *)pEntry->pUserData);
		PH7_ClassInstanceDeleteAttrEntry(pThis,pEntry);
	}
}
static int vm_builtin_Exception_wakeup(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pVal;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pThis == 0 ){
		return PH7_OK;
	}
	pVal = PH7_NativeAttr(pThis,EXC_MESSAGE);
	if( pVal && (pVal->iFlags & MEMOBJ_NULL) == 0 && (pVal->iFlags & MEMOBJ_STRING) == 0 ){
		VmExcDropSlot(pCtx->pVm,pThis,EXC_MESSAGE);
	}
	pVal = PH7_NativeAttr(pThis,EXC_CODE);
	if( pVal && (pVal->iFlags & MEMOBJ_NULL) == 0 && (pVal->iFlags & MEMOBJ_INT) == 0 ){
		VmExcDropSlot(pCtx->pVm,pThis,EXC_CODE);
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
/*
 * php's smart_str_append_zval: a scalar or an enum case, the way a trace argument
 * and an unhandled match case print one. A string is single-quoted, ESCAPED (`\n`,
 * `\\`, `\xNN` for anything outside printable ASCII) and cut after nMax bytes with
 * `...` inside the quotes -- nMax is zend.exception_string_param_max_len, so at 0
 * every non-empty string is `'...'` and the empty one `''`. A float takes php's
 * precision and always shows its fraction; an enum case prints `Enum::Case`.
 * Answers 0, appending nothing, for what php renders another way: an array, any
 * other object, a resource.
 */
PH7_PRIVATE int PH7_VmAppendTraceScalar(ph7_vm *pVm,SyBlob *pOut,ph7_value *pArg,sxi64 nMax)
{
	if( pArg == 0 || (pArg->iFlags & MEMOBJ_NULL) ){
		SyBlobAppend(pOut,"NULL",sizeof("NULL")-1);
		return 1;
	}
	if( pArg->iFlags & MEMOBJ_BOOL ){
		if( pArg->x.iVal ){
			SyBlobAppend(pOut,"true",sizeof("true")-1);
		}else{
			SyBlobAppend(pOut,"false",sizeof("false")-1);
		}
		return 1;
	}
	if( pArg->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_RES) ){
		return 0;
	}
	if( pArg->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pObj = (ph7_class_instance *)pArg->x.pOther;
		ph7_value *pName;
		if( pObj == 0 || pObj->pClass == 0 || (pObj->pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
			return 0;
		}
		pName = PH7_NativeAttr(pObj,"name");
		SyBlobFormat(pOut,"%z::",&pObj->pClass->sDisp);
		if( pName ){
			SyBlobAppend(pOut,SyBlobData(&pName->sBlob),SyBlobLength(&pName->sBlob));
		}
		return 1;
	}
	if( pArg->iFlags & MEMOBJ_STRING ){
		static const char zHex[] = "0123456789ABCDEF";
		const unsigned char *z = (const unsigned char *)SyBlobData(&pArg->sBlob);
		sxu32 n = SyBlobLength(&pArg->sBlob);
		sxu32 nKeep = (nMax < 0 || (sxu64)nMax >= n) ? n : (sxu32)nMax;
		sxu32 i;
		SyBlobAppend(pOut,"'",1);
		for( i = 0 ; i < nKeep ; i++ ){
			unsigned char c = z[i];
			char zEsc[4];
			if( c >= 32 && c <= 126 && c != '\\' ){
				SyBlobAppend(pOut,&z[i],1);
				continue;
			}
			zEsc[0] = '\\';
			switch( c ){
			case '\n':  zEsc[1] = 'n';  break;
			case '\r':  zEsc[1] = 'r';  break;
			case '\t':  zEsc[1] = 't';  break;
			case '\f':  zEsc[1] = 'f';  break;
			case '\v':  zEsc[1] = 'v';  break;
			case '\\': zEsc[1] = '\\'; break;
			case 27:    zEsc[1] = 'e';  break;
			default:
				zEsc[1] = 'x';
				zEsc[2] = zHex[c >> 4];
				zEsc[3] = zHex[c & 0xf];
				SyBlobAppend(pOut,zEsc,4);
				continue;
			}
			SyBlobAppend(pOut,zEsc,2);
		}
		if( nKeep < n ){
			SyBlobAppend(pOut,"...",sizeof("...")-1);
		}
		SyBlobAppend(pOut,"'",1);
		return 1;
	}
	{
		/* int / float: php prints the scalar itself -- but a trace FLOAT always
		 * shows its fraction (1.0, not the "1" the ordinary string cast produces),
		 * which is what tells a float argument apart from an int one. INF/NAN and
		 * the exponent forms already carry a marker. */
		ph7_value sTmp;
		const char *z;
		sxu32 n,i;
		int bMarked = 0;
		PH7_MemObjInit(&(*pVm),&sTmp);
		PH7_MemObjStore(pArg,&sTmp);
		PH7_MemObjToString(&sTmp);
		z = (const char *)SyBlobData(&sTmp.sBlob);
		n = SyBlobLength(&sTmp.sBlob);
		SyBlobAppend(pOut,z,n);
		if( pArg->iFlags & MEMOBJ_REAL ){
			for( i = 0 ; i < n ; ++i ){
				if( z[i] < '0' || z[i] > '9' ){
					if( z[i] != '-' && z[i] != '+' ){
						bMarked = 1;
						break;
					}
				}
			}
			if( !bMarked ){
				SyBlobAppend(pOut,".0",sizeof(".0")-1);
			}
		}
		PH7_MemObjRelease(&sTmp);
	}
	return 1;
}
/*
 * One argument of a trace frame, php's _build_trace_args: the scalar shapes above,
 * then `Array`, `Object(Class)` and `Resource id #N` for the rest.
 */
static void VmExcTraceArg(ph7_vm *pVm,SyBlob *pOut,ph7_value *pArg,sxi64 nMax)
{
	if( PH7_VmAppendTraceScalar(&(*pVm),pOut,pArg,nMax) ){
		return;
	}
	if( pArg->iFlags & MEMOBJ_HASHMAP ){
		SyBlobAppend(pOut,"Array",sizeof("Array")-1);
	}else if( pArg->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pObj = (ph7_class_instance *)pArg->x.pOther;
		SyBlobAppend(pOut,"Object(",sizeof("Object(")-1);
		if( pObj && pObj->pClass ){
			SyBlobFormat(pOut,"%z",&pObj->pClass->sDisp);
		}
		SyBlobAppend(pOut,")",sizeof(")")-1);
	}else{
		ph7_value sTmp;
		PH7_MemObjInit(&(*pVm),&sTmp);
		PH7_MemObjStore(pArg,&sTmp);
		PH7_MemObjToString(&sTmp);
		SyBlobAppend(pOut,SyBlobData(&sTmp.sBlob),SyBlobLength(&sTmp.sBlob));
		PH7_MemObjRelease(&sTmp);
	}
}
/* An element of a trace frame, or NULL when the frame does not carry it. */
static ph7_value * VmExcFrameField(ph7_vm *pVm,ph7_hashmap *pFrame,const char *zField)
{
	ph7_hashmap_node *pNode = 0;
	ph7_value sKey;
	sxi32 rc;
	SyString sName;
	SyStringInitFromBuf(&sName,zField,SyStrlen(zField));
	PH7_MemObjInitFromString(&(*pVm),&sKey,&sName);
	rc = PH7_HashmapLookup(pFrame,&sKey,&pNode);
	PH7_MemObjRelease(&sKey);
	if( rc != SXRET_OK || pNode == 0 ){
		return 0;
	}
	return (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pNode->nValIdx);
}
static void VmExcFrameStr(SyBlob *pOut,ph7_value *pVal)
{
	if( pVal && (pVal->iFlags & MEMOBJ_STRING) ){
		SyBlobAppend(pOut,SyBlobData(&pVal->sBlob),SyBlobLength(&pVal->sBlob));
	}
}
/* ...as a C string: up to its first NUL, which is where php's renderer stops an
 * anonymous class's name (`class@anonymous`, never the file:line tail behind it). */
static void VmExcFrameCStr(SyBlob *pOut,ph7_value *pVal)
{
	if( pVal && (pVal->iFlags & MEMOBJ_STRING) ){
		const char *z = (const char *)SyBlobData(&pVal->sBlob);
		sxu32 n = SyBlobLength(&pVal->sBlob), i;
		for( i = 0 ; i < n && z[i] != 0 ; ++i ){
		}
		SyBlobAppend(pOut,z,i);
	}
}
/* A slot's string form, taken through a COPY: converting the value in place
 * would rewrite the exception's own state. */
static void VmExcValueStr(ph7_vm *pVm,ph7_value *pVal,SyBlob *pOut)
{
	ph7_value sTmp;
	if( pVal == 0 ){
		return;
	}
	PH7_MemObjInit(&(*pVm),&sTmp);
	PH7_MemObjStore(pVal,&sTmp);
	PH7_MemObjToString(&sTmp);
	SyBlobAppend(pOut,SyBlobData(&sTmp.sBlob),SyBlobLength(&sTmp.sBlob));
	PH7_MemObjRelease(&sTmp);
}
/* Does the blob contain this literal? SyBlobSearch() is `#ifndef
 * PH7_DISABLE_BUILTIN_FUNC`, and the exception family exists in the tiny build
 * too, so the one search this file needs is spelled out. */
static int VmExcBlobHas(SyBlob *pBlob,const char *zPat,sxu32 nPat)
{
	const char *z = (const char *)SyBlobData(pBlob);
	sxu32 n = SyBlobLength(pBlob);
	sxu32 i;
	if( nPat == 0 || n < nPat ){
		return 0;
	}
	for( i = 0 ; i + nPat <= n ; i++ ){
		if( SyMemcmp((const void *)&z[i],(const void *)zPat,nPat) == 0 ){
			return 1;
		}
	}
	return 0;
}
/* php's `Z_OBJCE_P == zend_ce_type_error || == zend_ce_argument_count_error`:
 * the two classes whose message __toString finishes with " and defined". */
static int VmExcIsArgError(ph7_vm *pVm,ph7_class_instance *pExc)
{
	ph7_class *pClass = pExc ? pExc->pClass : 0;
	ph7_class *pType;
	if( pClass == 0 ){
		return 0;
	}
	pType = PH7_VmExtractClass(&(*pVm),"TypeError",sizeof("TypeError")-1,FALSE,0);
	if( pType && pClass == pType ){
		return 1;
	}
	pType = PH7_VmExtractClass(&(*pVm),"ArgumentCountError",sizeof("ArgumentCountError")-1,FALSE,0);
	return pType != 0 && pClass == pType;
}
/* php's TRACE_APPEND_KEY: a frame field that is there but not a string is
 * warned about by name and printed as `[unknown]`; one that is not there at all
 * prints nothing. */
static void VmExcFrameKey(ph7_vm *pVm,SyBlob *pOut,ph7_hashmap *pFrame,const char *zKey)
{
	ph7_value *pVal = VmExcFrameField(&(*pVm),pFrame,zKey);
	if( pVal == 0 ){
		return;
	}
	if( (pVal->iFlags & MEMOBJ_STRING) == 0 ){
		char zMsg[64];
		SyBufferFormat(zMsg,sizeof(zMsg),"Value for %s is not a string",zKey);
		PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,zMsg);
		SyBlobAppend(pOut,"[unknown]",sizeof("[unknown]")-1);
		return;
	}
	VmExcFrameCStr(pOut,pVal);
}
/*
 * php's zend_trace_to_string: one `#N file(line): Class->method(args)` line per
 * frame, then `#N {main}` with NO trailing newline. A frame with no `file` is
 * php's `[internal function]: `. A trace a script rewrote (reflection reaches the
 * private slot) is read the way php reads it: a frame that is not an array is
 * skipped with a warning, and a field of the wrong type is warned about and
 * stands in as `[unknown file]`, line 0 or `[unknown]`.
 */
PH7_PRIVATE void PH7_VmTraceToString(ph7_vm *pVm,ph7_value *pTrace,int bMainMarker,SyBlob *pOut)
{
	ph7_hashmap *pMap;
	ph7_hashmap_node *pEntry;
	sxu32 nFrame = 0;
	sxi64 nMax = PH7_VmIniGetInt(&(*pVm),"zend.exception_string_param_max_len",0);
	if( pTrace && (pTrace->iFlags & MEMOBJ_HASHMAP) && pTrace->x.pOther ){
		pMap = (ph7_hashmap *)pTrace->x.pOther;
		/* Insertion order is pFirst then the pPrev chain (rule 12). */
		for( pEntry = PH7_HashmapFirst(pMap) ; pEntry ; pEntry = pEntry->pPrev ){
			ph7_value *pFrameVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pEntry->nValIdx);
			ph7_hashmap *pFrame;
			ph7_value *pFile;
			if( pFrameVal == 0 ){
				continue;
			}
			if( (pFrameVal->iFlags & MEMOBJ_HASHMAP) == 0 ){
				char zMsg[64];
				SyBufferFormat(zMsg,sizeof(zMsg),"Expected array for frame %qd",
					pEntry->iType == HASHMAP_INT_NODE ? pEntry->xKey.iKey : (sxi64)0);
				PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,zMsg);
				continue;
			}
			pFrame = (ph7_hashmap *)pFrameVal->x.pOther;
			SyBlobFormat(pOut,"#%u ",nFrame);
			pFile = VmExcFrameField(&(*pVm),pFrame,"file");
			if( pFile && (pFile->iFlags & MEMOBJ_STRING) == 0 ){
				PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,"File name is not a string");
				SyBlobAppend(pOut,"[unknown file]: ",sizeof("[unknown file]: ")-1);
			}else if( pFile ){
				ph7_value *pLine = VmExcFrameField(&(*pVm),pFrame,"line");
				sxi64 iLine = 0;
				if( pLine && (pLine->iFlags & MEMOBJ_INT) ){
					iLine = pLine->x.iVal;
				}else if( pLine ){
					PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,"Line is not an int");
				}
				VmExcFrameStr(pOut,pFile);
				SyBlobFormat(pOut,"(%qd): ",iLine);
			}else{
				SyBlobAppend(pOut,"[internal function]: ",sizeof("[internal function]: ")-1);
			}
			VmExcFrameKey(&(*pVm),pOut,pFrame,"class");
			VmExcFrameKey(&(*pVm),pOut,pFrame,"type");
			VmExcFrameKey(&(*pVm),pOut,pFrame,"function");
			SyBlobAppend(pOut,"(",sizeof("(")-1);
			{
				ph7_value *pArgs = VmExcFrameField(&(*pVm),pFrame,"args");
				if( pArgs && (pArgs->iFlags & MEMOBJ_HASHMAP) == 0 ){
					PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,"args element is not an array");
				}else if( pArgs && pArgs->x.pOther ){
					ph7_hashmap *pArgMap = (ph7_hashmap *)pArgs->x.pOther;
					ph7_hashmap_node *pArg;
					int bFirst = 1;
					for( pArg = PH7_HashmapFirst(pArgMap) ; pArg ; pArg = pArg->pPrev ){
						if( !bFirst ){
							SyBlobAppend(pOut,", ",sizeof(", ")-1);
						}
						bFirst = 0;
						if( pArg->iType == HASHMAP_BLOB_NODE ){
							/* a named extra a variadic collected: php writes it `name: value` */
							SyBlobAppend(pOut,SyBlobData(&pArg->xKey.sKey),SyBlobLength(&pArg->xKey.sKey));
							SyBlobAppend(pOut,": ",sizeof(": ")-1);
						}
						VmExcTraceArg(&(*pVm),pOut,
							(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nValIdx),nMax);
					}
				}
			}
			SyBlobAppend(pOut,")\n",sizeof(")\n")-1);
			nFrame++;
		}
	}
	if( bMainMarker ){
		/* getTraceAsString() ends on the bottom marker; debug_print_backtrace()
		 * does not print one -- it stops after the last real frame. */
		SyBlobFormat(pOut,"#%u {main}",nFrame);
	}
}
static int vm_builtin_Exception_getTraceAsString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	SyBlob sOut;
	SXUNUSED(nArg); SXUNUSED(apArg);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	PH7_VmTraceToString(pCtx->pVm,pThis ? PH7_NativeAttr(pThis,EXC_TRACE) : 0,TRUE,&sOut);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * php's Exception::__toString.
 *
 *    C: message in file:line
 *    Stack trace:
 *    <trace>
 *
 * The PREVIOUS chain is part of the format and the ORDER is inverted: php builds
 * the string innermost-first and joins the shallower ones after `\n\nNext `, so
 * the root cause is printed first. The chunk answered a four-field space-joined
 * line instead — `file line code message` — which no php ever produced, and it is
 * what an uncaught exception, `echo $e` and `(string)$e` all show.
 *
 * The walk carries its ancestors on the C stack (rule 31): php protects each
 * object it visits and stops when it comes back round, and a `$a->previous = $b;
 * $b->previous = $a` pair must not spin.
 */
#define EXC_CHAIN_MAX 256
static int vm_builtin_Exception_toString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *apChain[EXC_CHAIN_MAX];
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sOut;
	int nChain = 0;
	int i,j;
	SXUNUSED(nArg); SXUNUSED(apArg);
	while( pThis && nChain < EXC_CHAIN_MAX ){
		ph7_class_instance *pPrev;
		for( j = 0 ; j < nChain ; j++ ){
			if( apChain[j] == pThis ){
				pThis = 0;    /* already on the chain: php's recursion protection */
				break;
			}
		}
		if( pThis == 0 ){
			break;
		}
		apChain[nChain++] = pThis;
		pPrev = PH7_NativeAttrObj(pThis,EXC_PREVIOUS);
		pThis = pPrev;
	}
	/* php formats the SHALLOWEST first and pushes each one it has already built
	 * behind the next, so the printed order is inverted: the ROOT CAUSE leads and
	 * every caller follows it after `\n\nNext `. */
	SyBlobInit(&sOut,&pVm->sAllocator);
	for( i = 0 ; i < nChain ; i++ ){
		ph7_class_instance *pExc = apChain[i];
		ph7_value *pLine = PH7_NativeAttr(pExc,EXC_LINE);
		SyBlob sMsg;
		SyBlob sThis;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobInit(&sThis,&pVm->sAllocator);
		VmExcValueStr(pVm,PH7_NativeAttr(pExc,EXC_MESSAGE),&sMsg);
		/* php's one message rewrite: a TypeError/ArgumentCountError raised at a
		 * CALL SITE says "..., called in F on line N", and __toString finishes the
		 * sentence with " and defined". */
		if( VmExcIsArgError(pVm,pExc)
		 && VmExcBlobHas(&sMsg,", called in ",sizeof(", called in ")-1) ){
			SyBlobAppend(&sMsg," and defined",sizeof(" and defined")-1);
		}
		SyBlobFormat(&sThis,"%z",&pExc->pClass->sDisp);
		if( SyBlobLength(&sMsg) > 0 ){
			SyBlobAppend(&sThis,": ",sizeof(": ")-1);
			SyBlobAppend(&sThis,SyBlobData(&sMsg),SyBlobLength(&sMsg));
		}
		SyBlobAppend(&sThis," in ",sizeof(" in ")-1);
		VmExcFrameStr(&sThis,PH7_NativeAttr(pExc,EXC_FILE));
		SyBlobFormat(&sThis,":%qd\nStack trace:\n",
			(pLine && (pLine->iFlags & MEMOBJ_INT)) ? pLine->x.iVal : (sxi64)0);
		PH7_VmTraceToString(pVm,PH7_NativeAttr(pExc,EXC_TRACE),TRUE,&sThis);
		if( SyBlobLength(&sOut) > 0 ){
			SyBlobAppend(&sThis,"\n\nNext ",sizeof("\n\nNext ")-1);
			SyBlobAppend(&sThis,SyBlobData(&sOut),SyBlobLength(&sOut));
		}
		SyBlobReset(&sOut);
		SyBlobAppend(&sOut,SyBlobData(&sThis),SyBlobLength(&sThis));
		SyBlobRelease(&sMsg);
		SyBlobRelease(&sThis);
	}
	if( nChain > 0 ){
		/* php keeps what it built in the private `string` slot, for an uncaught
		 * handler to read back -- which var_export() and a (array) cast see. */
		PH7_NativeSetAttrStr(pVm,apChain[0],EXC_STRING,(const char *)SyBlobData(&sOut),
			(int)SyBlobLength(&sOut));
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * The declaration. php's two roots carry the same eleven methods and the same
 * seven slots; the only difference php's stub records is `Error::$line`, which
 * has NO default where Exception's is 0.
 *
 * PH7_CLASS_NOCLONE on EVERY row: php refuses `clone $e` outright, and a native
 * subclass does not inherit its parent's class flags (rule 29).
 */
#define EXC_METHODS(zCtor,xCtor) \
	{ "__clone",          PH7_MOD_PRIVATE, "", "void", vm_builtin_Exception_clone }, \
	{ "__construct",      PH7_MOD_PUBLIC, zCtor, 0, xCtor }, \
	{ "__wakeup",         PH7_MOD_PUBLIC, "", "@void", vm_builtin_Exception_wakeup }, \
	{ "getMessage",       PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", "string", \
	  vm_builtin_Exception_getMessage }, \
	{ "getCode",          PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", 0, \
	  vm_builtin_Exception_getCode }, \
	{ "getFile",          PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", "string", \
	  vm_builtin_Exception_getFile }, \
	{ "getLine",          PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", "int", \
	  vm_builtin_Exception_getLine }, \
	{ "getTrace",         PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", "array", \
	  vm_builtin_Exception_getTrace }, \
	{ "getPrevious",      PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", "?Throwable", \
	  vm_builtin_Exception_getPrevious }, \
	{ "getTraceAsString", PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", "string", \
	  vm_builtin_Exception_getTraceAsString }, \
	{ "__toString",       PH7_MOD_PUBLIC, "", "string", vm_builtin_Exception_toString }
#define EXC_CTOR_SIG "string $message = \"\", int $code = 0, ?Throwable $previous = null"
/* php's seven slots, twice: the only difference between the two roots is
 * `Error::$line`, which php's stub declares with NO default where Exception's is
 * 0 (`PH7_NATIVE_VAL_NONE` — its hasDefaultValue() is false and the export
 * prints `protected int $line` bare). `message` and `code` are the two php leaves
 * UNTYPED, and its stub says why: BC, since a subclass may have assigned
 * anything to them. */
#define EXC_PROP_HEAD \
	{ EXC_MESSAGE,  PH7_MOD_PROTECTED, { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, 0 }, \
	{ EXC_STRING,   PH7_MOD_PRIVATE,   { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, "string" }, \
	{ EXC_CODE,     PH7_MOD_PROTECTED, { 0, 0, PH7_NATIVE_VAL_INT, 0, 0, 0.0 }, 0 }, \
	{ EXC_FILE,     PH7_MOD_PROTECTED, { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, "string" }
#define EXC_PROP_TAIL \
	{ EXC_TRACE,    PH7_MOD_PRIVATE,   { 0, 0, PH7_NATIVE_VAL_ARRAY, 0, 0, 0.0 }, "array" }, \
	{ EXC_PREVIOUS, PH7_MOD_PRIVATE,   { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, "?Throwable" }
static sxi32 VmInstallExceptions(ph7_vm *pVm)
{
	static const PH7_NativeMethodDef aExcMethod[] = {
		EXC_METHODS(EXC_CTOR_SIG,vm_builtin_Exception_construct)
	};
	static const PH7_NativePropDef aExcProp[] = {
		EXC_PROP_HEAD,
		{ EXC_LINE, PH7_MOD_PROTECTED, { 0, 0, PH7_NATIVE_VAL_INT, 0, 0, 0.0 }, "int" },
		EXC_PROP_TAIL
	};
	static const PH7_NativePropDef aErrProp[] = {
		EXC_PROP_HEAD,
		{ EXC_LINE, PH7_MOD_PROTECTED, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "int" },
		EXC_PROP_TAIL
	};
	static const PH7_NativePropDef aErrExcProp[] = {
		{ EXC_SEVERITY, PH7_MOD_PROTECTED, { 0, 0, PH7_NATIVE_VAL_INT, 1, 0, 0.0 }, "int" },
	};
	static const PH7_NativeMethodDef aFiberErrMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "", 0, vm_builtin_FiberError_construct },
	};
	static const PH7_NativeMethodDef aErrExcMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC,
		  "string $message = \"\", int $code = 0, int $severity = E_ERROR, "
		  "?string $filename = null, ?int $line = null, ?Throwable $previous = null", 0,
		  vm_builtin_ErrorException_construct },
		{ "getSeverity", PH7_MOD_PUBLIC|PH7_MOD_FINAL, "", "int",
		  vm_builtin_ErrorException_getSeverity },
	};
	static const PH7_NativeClassSpec aSpec[] = {
		{ "Exception", 0, "Throwable", PH7_CLASS_NOCLONE,
		  aExcMethod, SX_ARRAYSIZE(aExcMethod), 0, 0, aExcProp, SX_ARRAYSIZE(aExcProp), 0, 0, 0 },
		{ "Error", 0, "Throwable", PH7_CLASS_NOCLONE,
		  aExcMethod, SX_ARRAYSIZE(aExcMethod), 0, 0, aErrProp, SX_ARRAYSIZE(aErrProp), 0, 0, 0 },
		/* Zend's own subclasses, then ErrorException, then SPL's tree. Every row is
		 * declaration-only in php too. */
		{ "TypeError", "Error", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "ArgumentCountError", "TypeError", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "ValueError", "Error", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "FiberError", "Error", 0,
		  PH7_CLASS_FINAL|PH7_CLASS_NOINSTANTIATE|PH7_CLASS_NOCLONE,
		  aFiberErrMethod, SX_ARRAYSIZE(aFiberErrMethod), 0, 0, 0, 0, 0, 0, 0 },
		{ "AssertionError", "Error", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "ArithmeticError", "Error", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "DivisionByZeroError", "ArithmeticError", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "UnhandledMatchError", "Error", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		/* request_parse_body()'s refusal: Core's, an Exception and not an Error */
		{ "RequestParseBodyException", "Exception", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "CompileError", "Error", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "ParseError", "CompileError", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "ErrorException", "Exception", 0, PH7_CLASS_NOCLONE,
		  aErrExcMethod, SX_ARRAYSIZE(aErrExcMethod), 0, 0,
		  aErrExcProp, SX_ARRAYSIZE(aErrExcProp), 0, 0, 0 },
		{ "LogicException", "Exception", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "RuntimeException", "Exception", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "BadFunctionCallException", "LogicException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "BadMethodCallException", "BadFunctionCallException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "DomainException", "LogicException", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "InvalidArgumentException", "LogicException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "LengthException", "LogicException", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "OutOfRangeException", "LogicException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "OutOfBoundsException", "RuntimeException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "OverflowException", "RuntimeException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "RangeException", "RuntimeException", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "UnderflowException", "RuntimeException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "UnexpectedValueException", "RuntimeException", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "JsonException", "Exception", 0, PH7_CLASS_NOCLONE, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	};
	{
		sxi32 rc = PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
		if( rc == SXRET_OK ){
			/* php refuses `new FiberError` -- the engine is the only thing that
			 * raises one -- and words the refusal per class. */
			ph7_class *pFe = PH7_VmExtractClass(&(*pVm),"FiberError",
				sizeof("FiberError")-1,FALSE,0);
			if( pFe ){
				pFe->zNewRefusal = "The \"FiberError\" class is reserved for internal use "
					"and cannot be manually instantiated";
			}
		}
		return rc;
	}
}
/*
 * The eleven core interfaces, declared from C.
 *
 * They are contracts -- no method here has a body, every row is
 * PH7_MOD_ABSTRACT -- so the conversion is entirely about what the DECLARATION
 * says, which is where a chunk fell short in four php-visible ways:
 *
 *  - php's `interface Throwable extends Stringable`: the chunk redeclared
 *    __toString() on Throwable instead, so no Exception was ever Stringable
 *    (`$e instanceof Stringable` was false, and Reflection attributed the
 *    method to Throwable rather than printing php's `inherits Stringable`);
 *  - php declares a RETURN TYPE on all but three of these methods and marks
 *    nearly all of them TENTATIVE (the leading `@`, rule 45) -- a chunk has no
 *    way to say tentative at all;
 *  - php's `mixed` on ArrayAccess's offsets, which the chunk left untyped;
 *  - method ORDER, which Reflection prints: php lists Throwable's getPrevious
 *    before getTraceAsString, and Iterator's as current/next/key/valid/rewind.
 *
 * Order within the table is php's stub order too; the declare-then-link phases
 * of PH7_InstallNativeClasses let Throwable name Stringable and Iterator name
 * Traversable regardless of row order. An interface's parent is `zParent`, not
 * `zImplements` (Reflection walks pBase to attribute an inherited method).
 */
static sxi32 VmInstallCoreInterfaces(ph7_vm *pVm)
{
	static const PH7_NativeMethodDef aStringable[] = {
		{ "__toString", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "string", 0 },
	};
	static const PH7_NativeMethodDef aThrowable[] = {
		/* Not one of these is tentative: php's Throwable is a real contract. */
		{ "getMessage",       PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "string", 0 },
		{ "getCode",          PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", 0, 0 },
		{ "getFile",          PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "string", 0 },
		{ "getLine",          PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "int", 0 },
		{ "getTrace",         PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "array", 0 },
		{ "getPrevious",      PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "?Throwable", 0 },
		{ "getTraceAsString", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "string", 0 },
	};
	static const PH7_NativeMethodDef aArrayAccess[] = {
		{ "offsetExists", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "mixed $offset", "@bool", 0 },
		{ "offsetGet",    PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "mixed $offset", "@mixed", 0 },
		{ "offsetSet",    PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "mixed $offset, mixed $value",
		  "@void", 0 },
		{ "offsetUnset",  PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "mixed $offset", "@void", 0 },
	};
	static const PH7_NativeMethodDef aCountable[] = {
		{ "count", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@int", 0 },
	};
	static const PH7_NativeMethodDef aJsonSerializable[] = {
		{ "jsonSerialize", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@mixed", 0 },
	};
	/* The concrete cases()/from()/tryFrom() an enum gets are native methods
	 * declared to match these (oo_native.c, PH7_InstallEnumInterfaceMethods). */
	static const PH7_NativeMethodDef aUnitEnum[] = {
		{ "cases", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_ABSTRACT, "", "array", 0 },
	};
	static const PH7_NativeMethodDef aBackedEnum[] = {
		{ "from",    PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_ABSTRACT, "string|int $value",
		  "static", 0 },
		{ "tryFrom", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_ABSTRACT, "string|int $value",
		  "?static", 0 },
	};
	static const PH7_NativeMethodDef aIterator[] = {
		{ "current", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@mixed", 0 },
		{ "next",    PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@void", 0 },
		{ "key",     PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@mixed", 0 },
		{ "valid",   PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@bool", 0 },
		{ "rewind",  PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@void", 0 },
	};
	static const PH7_NativeMethodDef aIteratorAggregate[] = {
		{ "getIterator", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", "@Traversable", 0 },
	};
	/* php's legacy Serializable declares NO return type on either method. */
	static const PH7_NativeMethodDef aSerializable[] = {
		{ "serialize",   PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "", 0, 0 },
		{ "unserialize", PH7_MOD_PUBLIC|PH7_MOD_ABSTRACT, "string $data", 0, 0 },
	};
	static const PH7_NativeClassSpec aSpec[] = {
		{ "Traversable", 0, 0, PH7_CLASS_INTERFACE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "Stringable", 0, 0, PH7_CLASS_INTERFACE,
		  aStringable, SX_ARRAYSIZE(aStringable), 0, 0, 0, 0, 0, 0, 0 },
		{ "Throwable", "Stringable", 0, PH7_CLASS_INTERFACE,
		  aThrowable, SX_ARRAYSIZE(aThrowable), 0, 0, 0, 0, 0, 0, 0 },
		{ "ArrayAccess", 0, 0, PH7_CLASS_INTERFACE,
		  aArrayAccess, SX_ARRAYSIZE(aArrayAccess), 0, 0, 0, 0, 0, 0, 0 },
		{ "Countable", 0, 0, PH7_CLASS_INTERFACE,
		  aCountable, SX_ARRAYSIZE(aCountable), 0, 0, 0, 0, 0, 0, 0 },
		{ "JsonSerializable", 0, 0, PH7_CLASS_INTERFACE,
		  aJsonSerializable, SX_ARRAYSIZE(aJsonSerializable), 0, 0, 0, 0, 0, 0, 0 },
		{ "UnitEnum", 0, 0, PH7_CLASS_INTERFACE,
		  aUnitEnum, SX_ARRAYSIZE(aUnitEnum), 0, 0, 0, 0, 0, 0, 0 },
		{ "BackedEnum", "UnitEnum", 0, PH7_CLASS_INTERFACE,
		  aBackedEnum, SX_ARRAYSIZE(aBackedEnum), 0, 0, 0, 0, 0, 0, 0 },
		{ "Iterator", "Traversable", 0, PH7_CLASS_INTERFACE,
		  aIterator, SX_ARRAYSIZE(aIterator), 0, 0, 0, 0, 0, 0, 0 },
		{ "IteratorAggregate", "Traversable", 0, PH7_CLASS_INTERFACE,
		  aIteratorAggregate, SX_ARRAYSIZE(aIteratorAggregate), 0, 0, 0, 0, 0, 0, 0 },
		{ "Serializable", 0, 0, PH7_CLASS_INTERFACE,
		  aSerializable, SX_ARRAYSIZE(aSerializable), 0, 0, 0, 0, 0, 0, 0 },
	};
	return PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
}
/*
 * ---------------------------------------------------------------------------
 * php's Directory — the object `dir()` answers.
 *
 * php declares it FINAL with **no constructor at all**: the class is created by
 * `dir()` and `new Directory` is refused in the create_object handler, with a
 * sentence that names dir() as the way to get one. Its two slots are
 * `public protected(set) readonly`, so a script can read `$d->path` and never
 * write it, and its three methods declare return types (`read(): string|false`).
 * The chunk had a public constructor, a __destruct php does not declare, no
 * types anywhere and writable slots.
 * ---------------------------------------------------------------------------
 */
#define DIR_HANDLE "handle"
#define DIR_PATH   "path"
/*
 * Forward one method to the engine's own directory builtin (rule 7: call, don't
 * reimplement). php's Directory methods are `php_stream_readdir(...)` on the very
 * stream `readdir()` uses, and a CLOSED handle is a TypeError there — the one
 * place php's wording names the class rather than the function.
 */
static int VmDirClosed(ph7_value *pHandle)
{
	io_private *pDev = (io_private *)pHandle->x.pOther;
	return IO_PRIVATE_INVALID(pDev);
}
static int VmDirForward(ph7_context *pCtx,const char *zFunc,const char *zMethod)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pHandle = pThis ? PH7_NativeAttr(pThis,DIR_HANDLE) : 0;
	ph7_value *apArg[1];
	ph7_value sResult;
	ph7_value sName;
	SyString sStr;
	sxi32 rc;
	/* php's check is `php_stream_from_zval` on a stream it CLOSED: closedir()
	 * keeps the resource alive and marks it (gettype() answers
	 * "resource (closed)"), so the test is the magic, not the type. */
	if( pHandle == 0 || (pHandle->iFlags & MEMOBJ_RES) == 0 ){
		/* no resource in the slot at all: a Directory Reflection made without
		 * dir() (its handle is still uninitialized) */
		return PH7_VmThrowException(pCtx,"Error","Internal directory stream has been altered");
	}
	if( VmDirClosed(pHandle) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"Directory::%s(): cannot use Directory resource after it has been closed",
			zMethod);
	}
	SyStringInitFromBuf(&sStr,zFunc,SyStrlen(zFunc));
	PH7_MemObjInit(pCtx->pVm,&sName);
	PH7_MemObjInitFromString(pCtx->pVm,&sName,&sStr);
	PH7_MemObjInit(pCtx->pVm,&sResult);
	apArg[0] = pHandle;
	rc = PH7_VmCallUserFunction(pCtx->pVm,&sName,1,apArg,&sResult);
	PH7_MemObjRelease(&sName);
	if( rc == SXRET_OK ){
		ph7_result_value(pCtx,&sResult);
	}
	PH7_MemObjRelease(&sResult);
	return PH7_OK;
}
static int vm_builtin_Directory_read(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmDirForward(pCtx,"readdir","read");
}
static int vm_builtin_Directory_rewind(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmDirForward(pCtx,"rewinddir","rewind");
}
static int vm_builtin_Directory_close(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VmDirForward(pCtx,"closedir","close");
}
static sxi32 VmInstallDirectory(ph7_vm *pVm)
{
	static const PH7_NativePropDef aDirProp[] = {
		{ DIR_PATH,   PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "string" },
		{ DIR_HANDLE, PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "mixed" },
	};
	static const PH7_NativeMethodDef aDirMethod[] = {
		{ "close",  PH7_MOD_PUBLIC, "", "void", vm_builtin_Directory_close },
		{ "rewind", PH7_MOD_PUBLIC, "", "void", vm_builtin_Directory_rewind },
		{ "read",   PH7_MOD_PUBLIC, "", "string|false", vm_builtin_Directory_read },
	};
	static const PH7_NativeClassSpec sSpec = {
		/* php 8.5: a Directory is made by dir() only, and is neither copied nor
		 * serialized -- its handle is a live directory stream */
		"Directory", 0, 0, PH7_CLASS_FINAL|PH7_CLASS_NOINSTANTIATE|PH7_CLASS_NOCLONE|PH7_CLASS_NOSERIALIZE,
		aDirMethod, SX_ARRAYSIZE(aDirMethod), 0, 0,
		aDirProp, SX_ARRAYSIZE(aDirProp), 0, 0, 0
	};
	sxi32 rc = PH7_InstallNativeClasses(&(*pVm),&sSpec,1);
	if( rc == SXRET_OK ){
		ph7_class *pClass = PH7_VmExtractClass(&(*pVm),"Directory",sizeof("Directory")-1,FALSE,0);
		if( pClass ){
			/* php words this refusal per class rather than with the generic
			 * "Instantiation of class %s is not allowed". */
			pClass->zNewRefusal = "Cannot directly construct Directory, use dir() instead";
		}
	}
	return rc;
}
/*
 * ---------------------------------------------------------------------------
 * php's attribute classes.
 *
 * Each carries an ATTRIBUTE of its own — `#[Attribute(Attribute::TARGET_CLASS)]`
 * on Attribute, a target mask on every other one — and those records are
 * load-bearing rather than decorative: the engine reads them to decide whether a
 * user's `#[Deprecated]` may sit where it does, and ReflectionAttribute answers
 * them. A compiled attribute holds its argument as byte-code, so this is what
 * `PH7_NativeClassAddAttribute()` exists for (rule 11's next unused corner,
 * exercised here): the argument rides as a literal.
 *
 * php's Deprecated mask is 87 — TARGET_CLASS|FUNCTION|METHOD|CLASS_CONSTANT|
 * CONSTANT — where the chunk wrote 86 and left the CLASS bit out.
 *
 * Three of them declare NOTHING but their own mask, because what they mean is a
 * question something else asks: `#[AllowDynamicProperties]` is read by the
 * dynamic-property decision at the write site, `#[SensitiveParameter]` by the
 * backtrace builder, `#[ReturnTypeWillChange]` by php's tentative-return-type
 * check (OoTentativeReturnCheck, which it silences). They still have to EXIST: a program that spells one and then asks
 * `getAttributes()[0]->newInstance()` gets php's object, not
 * `Attribute class "AllowDynamicProperties" not found`.
 *
 * `SensitiveParameterValue` is not an attribute at all — it is the box php puts
 * a redacted argument in — but it belongs to the same feature and to the same
 * declaration site.
 * ---------------------------------------------------------------------------
 */
/* php declares `public function __construct()` on the three marker attributes, so
 * Reflection reports one and `new AllowDynamicProperties(1)` is an
 * ArgumentCountError. The body has nothing to do: the object carries no state. */
static int vm_builtin_AttrMarker_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	return PH7_OK;
}
/* SensitiveParameterValue::__construct(mixed $value) / getValue() / __debugInfo() */
#define SPV_SLOT "value"
/*
 * A readonly property php's own constructor writes through the ordinary property
 * handler: calling `__construct` a second time meets the initialized slot and is
 * "Cannot modify readonly property C::$p". Answers 1 (thrown) when zProp is set.
 */
static int VmNativeReadonlyTaken(ph7_context *pCtx,ph7_class_instance *pThis,const char *zProp)
{
	if( PH7_NativeAttrIsUninit(pThis,zProp) ){
		return 0;
	}
	PH7_VmThrowException(pCtx,"Error","Cannot modify readonly property %z::$%s",
		&pThis->pClass->sDisp,zProp);
	return 1;
}
static int vm_builtin_SensitiveParameterValue_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( pThis && VmNativeReadonlyTaken(pCtx,pThis,SPV_SLOT) ){
		return PH7_OK;
	}
	if( pThis && nArg > 0 ){
		PH7_NativeSetProp(pCtx->pVm,pThis,SPV_SLOT,sizeof(SPV_SLOT)-1,apArg[0]);
	}
	return PH7_OK;
}
static int vm_builtin_SensitiveParameterValue_getValue(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pVal = pThis ? PH7_NativeAttr(pThis,SPV_SLOT) : 0;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pVal ){
		ph7_result_value(pCtx,pVal);
	}else{
		ph7_result_null(pCtx);
	}
	return PH7_OK;
}
static int vm_builtin_SensitiveParameterValue_debugInfo(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pOut = ph7_context_new_array(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pOut == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_result_value(pCtx,pOut);
	return PH7_OK;
}
/*
 * php gives the class a `get_properties_for` handler that answers NULL for every
 * purpose, so the box shows nothing to var_export, the `(array)` cast or
 * json_encode either — not just to var_dump's `__debugInfo()`. The point of the
 * class is that the value it holds does not leak onto a display surface.
 */
static sxi32 VmPresentSensitiveParameterValue(ph7_vm *pVm,ph7_class_instance *pThis,
	ph7_value *pOut,int bDebug)
{
	SXUNUSED(pVm);
	SXUNUSED(pThis);
	SXUNUSED(pOut);
	SXUNUSED(bDebug);
	return SXRET_OK;   /* the empty shape, both handlers */
}
static int vm_builtin_Attribute_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( pThis ){
		PH7_NativeSetAttrInt(pCtx->pVm,pThis,"flags",
			nArg > 0 ? ph7_value_to_int64(apArg[0]) : 127);
	}
	return PH7_OK;
}
/* NoDiscard::__construct(?string $message = null) */
static int vm_builtin_NoDiscard_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value sVal;
	if( pThis == 0 || VmNativeReadonlyTaken(pCtx,pThis,"message") ){
		return PH7_OK;
	}
	PH7_MemObjInit(pCtx->pVm,&sVal);
	if( nArg > 0 ){
		PH7_MemObjStore(apArg[0],&sVal);
		if( (sVal.iFlags & (MEMOBJ_NULL|MEMOBJ_STRING)) == 0 ){
			/* `?string $message`: the screen admitted a scalar or a Stringable,
			 * and php's parameter holds it CONVERTED (`new NoDiscard(5)` is "5") */
			PH7_MemObjToStringUV(&sVal);
		}
	}
	PH7_NativeSetProp(pCtx->pVm,pThis,"message",sizeof("message")-1,&sVal);
	PH7_MemObjRelease(&sVal);
	return PH7_OK;
}
static int vm_builtin_Deprecated_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	static const char *const azSlot[] = { "message", "since" };
	int n;
	if( pThis == 0 ){
		return PH7_OK;
	}
	for( n = 0 ; n < 2 ; n++ ){
		ph7_value sVal;
		if( VmNativeReadonlyTaken(pCtx,pThis,azSlot[n]) ){
			return PH7_OK;
		}
		PH7_MemObjInit(pCtx->pVm,&sVal);
		if( n < nArg ){
			PH7_MemObjStore(apArg[n],&sVal);
			if( (sVal.iFlags & (MEMOBJ_NULL|MEMOBJ_STRING)) == 0 ){
				PH7_MemObjToStringUV(&sVal);   /* (`?string`, as NoDiscard's) */
			}
		}
		PH7_NativeSetProp(pCtx->pVm,pThis,azSlot[n],SyStrlen(azSlot[n]),&sVal);
		PH7_MemObjRelease(&sVal);
	}
	return PH7_OK;
}
static sxi32 VmInstallAttributes(ph7_vm *pVm)
{
	static const PH7_NativeConstDef aAttrConst[] = {
		{ "TARGET_CLASS",          PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 1, 0, 0.0 },
		{ "TARGET_FUNCTION",       PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 2, 0, 0.0 },
		{ "TARGET_METHOD",         PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 4, 0, 0.0 },
		{ "TARGET_PROPERTY",       PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 8, 0, 0.0 },
		{ "TARGET_CLASS_CONSTANT", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 16, 0, 0.0 },
		{ "TARGET_PARAMETER",      PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 32, 0, 0.0 },
		{ "TARGET_CONSTANT",       PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 64, 0, 0.0 },
		{ "TARGET_ALL",            PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 127, 0, 0.0 },
		{ "IS_REPEATABLE",         PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 128, 0, 0.0 },
	};
	/* php declares `public int $flags;` — typed, NO default (the constructor is
	 * the only writer), which is what the chunk's `public $flags;` could not say. */
	static const PH7_NativePropDef aAttrProp[] = {
		{ "flags", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "int" },
	};
	static const PH7_NativeMethodDef aAttrMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "int $flags = Attribute::TARGET_ALL", 0,
		  vm_builtin_Attribute_construct },
	};
	static const PH7_NativePropDef aDepProp[] = {
		{ "message", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "?string" },
		{ "since",   PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "?string" },
	};
	static const PH7_NativeMethodDef aDepMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "?string $message = null, ?string $since = null", 0,
		  vm_builtin_Deprecated_construct },
	};
	/* NoDiscard is Deprecated's shape minus the `since`. */
	static const PH7_NativePropDef aNdProp[] = {
		{ "message", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "?string" },
	};
	static const PH7_NativeMethodDef aNdMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "?string $message = null", 0,
		  vm_builtin_NoDiscard_construct },
	};
	/* The three markers: one argless constructor each and no state at all. */
	static const PH7_NativeMethodDef aMarkerMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "", 0, vm_builtin_AttrMarker_construct },
	};
	static const PH7_NativePropDef aSpvProp[] = {
		{ SPV_SLOT, PH7_MOD_PRIVATE|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "mixed" },
	};
	static const PH7_NativeMethodDef aSpvMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "mixed $value", 0,
		  vm_builtin_SensitiveParameterValue_construct },
		{ "getValue",    PH7_MOD_PUBLIC, "", "mixed",
		  vm_builtin_SensitiveParameterValue_getValue },
		{ "__debugInfo", PH7_MOD_PUBLIC, "", "array",
		  vm_builtin_SensitiveParameterValue_debugInfo },
	};
	static const PH7_NativeClassSpec aSpec[] = {
		{ "Attribute", 0, 0, PH7_CLASS_FINAL,
		  aAttrMethod, SX_ARRAYSIZE(aAttrMethod), aAttrConst, SX_ARRAYSIZE(aAttrConst),
		  aAttrProp, SX_ARRAYSIZE(aAttrProp), 0, 0, 0 },
		{ "Deprecated", 0, 0, PH7_CLASS_FINAL,
		  aDepMethod, SX_ARRAYSIZE(aDepMethod), 0, 0,
		  aDepProp, SX_ARRAYSIZE(aDepProp), 0, 0, 0 },
		{ "AllowDynamicProperties", 0, 0, PH7_CLASS_FINAL,
		  aMarkerMethod, SX_ARRAYSIZE(aMarkerMethod), 0, 0, 0, 0, 0, 0, 0 },
		{ "SensitiveParameter", 0, 0, PH7_CLASS_FINAL,
		  aMarkerMethod, SX_ARRAYSIZE(aMarkerMethod), 0, 0, 0, 0, 0, 0, 0 },
		{ "ReturnTypeWillChange", 0, 0, PH7_CLASS_FINAL,
		  aMarkerMethod, SX_ARRAYSIZE(aMarkerMethod), 0, 0, 0, 0, 0, 0, 0 },
		{ "Override", 0, 0, PH7_CLASS_FINAL,
		  aMarkerMethod, SX_ARRAYSIZE(aMarkerMethod), 0, 0, 0, 0, 0, 0, 0 },
		{ "NoDiscard", 0, 0, PH7_CLASS_FINAL,
		  aNdMethod, SX_ARRAYSIZE(aNdMethod), 0, 0,
		  aNdProp, SX_ARRAYSIZE(aNdProp), 0, 0, 0 },
		/* php 8.5's marker for an attribute whose TARGET is checked late. It is
		 * the one attribute class php declares with no constructor at all --
		 * every other marker here has the empty one -- so a script writes it
		 * bare and `newInstance()` builds it with nothing. */
		{ "DelayedTargetValidation", 0, 0, PH7_CLASS_FINAL,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		/* php refuses BOTH directions for the box (ZEND_ACC_NOT_SERIALIZABLE), which
		 * is the whole point: a redacted value must not reach a payload either. */
		{ "SensitiveParameterValue", 0, 0, PH7_CLASS_FINAL|PH7_CLASS_NOSERIALIZE,
		  aSpvMethod, SX_ARRAYSIZE(aSpvMethod), 0, 0,
		  aSpvProp, SX_ARRAYSIZE(aSpvProp), 0, 0,
		  VmPresentSensitiveParameterValue },
	};
	/* Each attribute class's own `#[Attribute(mask)]`, php's masks verbatim. The
	 * literal rows are STATIC because PH7_NativeClassAddAttribute keeps a pointer
	 * to them for the VM's lifetime. */
	static const PH7_NativeAttrArg aMaskClass[]  = { { 0, { 0, 0, PH7_NATIVE_VAL_INT, 1,  0, 0.0 } } };
	static const PH7_NativeAttrArg aMaskDep[]    = { { 0, { 0, 0, PH7_NATIVE_VAL_INT, 87, 0, 0.0 } } };
	static const PH7_NativeAttrArg aMaskParam[]  = { { 0, { 0, 0, PH7_NATIVE_VAL_INT, 32, 0, 0.0 } } };
	static const PH7_NativeAttrArg aMaskMethod[] = { { 0, { 0, 0, PH7_NATIVE_VAL_INT, 4,  0, 0.0 } } };
	static const PH7_NativeAttrArg aMaskMembr[]  = { { 0, { 0, 0, PH7_NATIVE_VAL_INT, 12, 0, 0.0 } } };
	static const PH7_NativeAttrArg aMaskCallee[] = { { 0, { 0, 0, PH7_NATIVE_VAL_INT, 6,  0, 0.0 } } };
	static const PH7_NativeAttrArg aMaskAll[]    = { { 0, { 0, 0, PH7_NATIVE_VAL_INT, 127,0, 0.0 } } };
	static const struct {
		const char *zClass;
		const PH7_NativeAttrArg *aArg;   /* php's TARGET_* mask for that class */
	} aOwnAttr[] = {
		{ "Attribute",              aMaskClass  },   /* TARGET_CLASS */
		{ "Deprecated",             aMaskDep    },   /* CLASS|FUNCTION|METHOD|CLASS_CONSTANT|CONSTANT */
		{ "AllowDynamicProperties", aMaskClass  },   /* TARGET_CLASS */
		{ "SensitiveParameter",     aMaskParam  },   /* TARGET_PARAMETER */
		{ "ReturnTypeWillChange",   aMaskMethod },   /* TARGET_METHOD */
		{ "Override",               aMaskMembr  },   /* METHOD|PROPERTY (php 8.5) */
		{ "NoDiscard",              aMaskCallee },   /* FUNCTION|METHOD (php 8.5) */
		{ "DelayedTargetValidation", aMaskAll   },   /* TARGET_ALL (php 8.5) */
	};
	sxi32 rc = PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
	sxu32 n;
	for( n = 0 ; rc == SXRET_OK && n < SX_ARRAYSIZE(aOwnAttr) ; ++n ){
		rc = PH7_NativeClassAddAttribute(&(*pVm),
			PH7_VmExtractClass(&(*pVm),aOwnAttr[n].zClass,
				(sxu32)SyStrlen(aOwnAttr[n].zClass),FALSE,0),
			"Attribute",aOwnAttr[n].aArg,1);
	}
	return rc;
}
/*
 * stdClass and Random\RandomException.
 *
 * stdClass is EMPTY in php too — it holds only dynamic properties — so the whole
 * declaration is the row. `Random\RandomException` is the first NAMESPACED class
 * declared from C: the engine keys its class table by the FULLY QUALIFIED name
 * (the compiler resolves `namespace Random { class RandomException }` to exactly
 * this string before installing), so a spec row spells the FQN and needs no
 * namespace machinery at all. It also retires the chunk this file kept ALONE for
 * it, whose comment explains why: a `namespace` declaration is not reset at its
 * closing brace here, so anything following it in the same chunk would have
 * leaked into the Random namespace.
 */
static sxi32 VmInstallStdClasses(ph7_vm *pVm)
{
	static const PH7_NativeClassSpec aSpec[] = {
		{ "stdClass", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		/* unserialize()'s carrier for a disallowed or unknown class: as empty as
		 * stdClass (its properties are the payload's, created dynamically); what
		 * makes it special is the pVm->pIncClass checks at the access sites. */
		{ "__PHP_Incomplete_Class", 0, 0, PH7_CLASS_FINAL, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "Random\\RandomException", "Exception", 0, PH7_CLASS_NOCLONE,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		/* php 8.5's filter exceptions: FILTER_THROW_ON_FAILURE raises the second,
		 * and the first is the base a caller catches to mean "any filter error". */
		{ "Filter\\FilterException", "Exception", 0, 0,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "Filter\\FilterFailedException", "Filter\\FilterException", 0, 0,
		  0, 0, 0, 0, 0, 0, 0, 0, 0 },
	};
	/* php's stubs declare the two carriers of dynamic properties
	 * `#[\AllowDynamicProperties]`, and Reflection reports it on them. */
	static const char *azDynamic[] = { "stdClass", "__PHP_Incomplete_Class" };
	sxi32 rc = PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
	sxu32 n;
	for( n = 0 ; rc == SXRET_OK && n < SX_ARRAYSIZE(azDynamic) ; ++n ){
		rc = PH7_NativeClassAddAttribute(&(*pVm),
			PH7_VmExtractClass(&(*pVm),azDynamic[n],(sxu32)SyStrlen(azDynamic[n]),FALSE,0),
			"AllowDynamicProperties",0,0);
	}
	return rc;
}
PH7_PRIVATE sxi32 PH7_VmInstallBuiltinLib(ph7_vm *pVm)
{
	SyString sBuiltin;
	/* The interfaces first: everything below implements one of them
	 * (Exception implements Throwable). */
	VmInstallCoreInterfaces(&(*pVm));
	VmInstallExceptions(&(*pVm));
	VmInstallStdClasses(&(*pVm));
	VmInstallDirectory(&(*pVm));
	VmInstallAttributes(&(*pVm));
	SyStringInitFromBuf(&sBuiltin,PH7_BUILTIN_LIB,sizeof(PH7_BUILTIN_LIB)-1);
	/* Compile the built-in library */
	VmEvalChunk(&(*pVm),0,&sBuiltin,PH7_PHP_ONLY,FALSE);
#ifdef PH7_DISABLE_DISK_IO
	{
		/* no stat cache without the file layer: php's answer on a clean cache */
		static const char zNoDisk[] =
			"function clearstatcache(bool $clear_realpath_cache = false, string $filename = ''): void {}";
		SyStringInitFromBuf(&sBuiltin,zNoDisk,sizeof(zNoDisk)-1);
		VmEvalChunk(&(*pVm),0,&sBuiltin,PH7_PHP_ONLY,FALSE);
	}
#endif
	return SXRET_OK;
}
