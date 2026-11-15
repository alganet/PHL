--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class resolves its constants, then its instance defaults, then its statics, once
--DESCRIPTION--
php resolves a class the first time it is instantiated, a static property
of it is touched or its defaults are listed: every constant, then every
instance default (the parent class's table first, an inherited default
evaluated again in the child's own copy), then the statics. A diagnostic
an instance default raises is said there and never again; a typed one was
said twice, a static access did not resolve the instance defaults, the
statics came first, and the listing readers evaluated a resolved default
over again. An undefined constant as an instance default names the line
that resolved the class.
--FILE--
<?php
set_error_handler(function ($n, $m, $f, $l) { echo "E[$l]: $m\n"; return true; });
class Dep { #[\Deprecated] const A = 1; #[\Deprecated] const B = 2; #[\Deprecated] const C = 3; #[\Deprecated] const D = 4; }
echo "== typed instance default\n";
class T1 { public int $i = Dep::A; }
new T1; new T1; echo "done\n";
echo "== constant, instance, static\n";
class T2 { public static $s = Dep::A; public $i = Dep::B; const K = Dep::C; }
new T2; echo "done\n";
echo "== a static access resolves the instance defaults\n";
class T3 { public static $s = 0; public $i = Dep::D; }
echo T3::$s, "\n"; new T3; echo "done\n";
echo "== parent first\n";
class P4 { public $i = Dep::A; }
class C4 extends P4 { public $j = Dep::B; }
new C4; echo "c4\n"; new P4; echo "p4\n"; new C4; echo "done\n";
echo "== get_class_vars resolves\n";
class T5 { public $i = Dep::C; }
get_class_vars('T5'); echo "listed\n"; new T5; echo "done\n";
echo "== reflection reads the resolved table\n";
class R1 { public $i = Dep::A; public float $f = 3; }
$r = new ReflectionClass('R1');
var_dump($r->getDefaultProperties());
var_dump((new ReflectionProperty('R1', 'i'))->getDefaultValue());
var_dump(get_class_vars('R1'));
new R1; echo "done\n";
echo "== getDefaultValue() does not resolve\n";
class R2 { public $i = Dep::B; }
var_dump((new ReflectionProperty('R2', 'i'))->getDefaultValue());
new R2; echo "done\n";
echo "== an undefined constant names the resolving line\n";
class R3 { public $i = UNDEFINED_K; }
try { get_class_vars('R3'); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n"; }
try { new R3; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n"; }
echo "== a failed type check at a static access\n";
define("SX", "x");
class R4 { public static $s = 1; public int $i = SX; }
try { echo R4::$s; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n"; }
try { echo R4::$s; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n"; }
?>
--EXPECT--
== typed instance default
E[5]: Constant Dep::A is deprecated
done
== constant, instance, static
E[8]: Constant Dep::C is deprecated
E[8]: Constant Dep::B is deprecated
E[8]: Constant Dep::A is deprecated
done
== a static access resolves the instance defaults
E[11]: Constant Dep::D is deprecated
0
done
== parent first
E[14]: Constant Dep::A is deprecated
E[14]: Constant Dep::A is deprecated
E[15]: Constant Dep::B is deprecated
c4
p4
done
== get_class_vars resolves
E[18]: Constant Dep::C is deprecated
listed
done
== reflection reads the resolved table
E[21]: Constant Dep::A is deprecated
array(2) {
  ["i"]=>
  int(1)
  ["f"]=>
  float(3)
}
int(1)
array(2) {
  ["i"]=>
  int(1)
  ["f"]=>
  float(3)
}
done
== getDefaultValue() does not resolve
E[28]: Constant Dep::B is deprecated
int(2)
E[28]: Constant Dep::B is deprecated
done
== an undefined constant names the resolving line
Error: Undefined constant "UNDEFINED_K" @33
Error: Undefined constant "UNDEFINED_K" @34
== a failed type check at a static access
TypeError: Cannot assign string to property R4::$i of type int @38
TypeError: Cannot assign string to property R4::$i of type int @39