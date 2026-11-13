--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`C::${f()} = v()` runs the static property's name before the value, as php does
--DESCRIPTION--
php compiles a static property's computed name where it is written, ahead of
the assigned value, as it does a subscript's or a property's: `C::${f()} = v()`
calls f() first, for every assignment shape (`=`, `.=`, `??=`, `=&`, a
subscript below it, destructuring). A plain `${$k}` or `$$k` name stays the
fetch's own operand. Here the name ran after the value.
--FILE--
<?php
set_error_handler(function($n, $m) { echo "[$m]\n"; return true; });
class C { public static $p = 'a'; public static $q = null; public static $arr = []; public static $r; }
function nm($n = 'p') { echo "name $n\n"; return $n; }
function vl($v = 'x') { echo "value $v\n"; return $v; }
function cl() { echo "class\n"; return 'C'; }
C::${nm()} = vl(); var_dump(C::$p);
C::${nm()} .= vl('y'); var_dump(C::$p);
C::${nm('q')} ??= vl('z'); var_dump(C::$q);
C::${nm('q')} ??= vl('w'); var_dump(C::$q);
C::${nm('arr')}[nm('k')] = vl('e'); var_dump(C::$arr);
C::${nm('arr')}[] = vl('f'); var_dump(C::$arr);
cl()::${nm()} = vl('g'); var_dump(C::$p);
$x = 1; C::${nm('r')} =& $x; $x = 2; var_dump(C::$r);
C::$p = 1; C::${nm('p')}++; var_dump(C::$p);
[C::${nm('p')}, C::${nm('q')}] = [vl('l1'), vl('l2')]; var_dump(C::$p, C::$q);
$k = 'p'; C::${$k} = vl('h'); C::$$k = vl('i'); var_dump(C::$p);
C::${'p'} = vl('j'); var_dump(C::$p);
try { C::${nm('nope')} = vl('n'); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { C::${nm('nope')} .= vl('n2'); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
function inner() { C::${nm()} = vl('fn'); var_dump(C::$p); $f = fn() => C::${nm('q')} = vl('arrow'); $f(); var_dump(C::$q); }
inner();
$r = (C::${nm()} = vl('expr')) . '!'; var_dump($r);
echo C::${nm()} = C::${nm('q')} = vl('chain'), "\n";
echo "done\n";
--EXPECT--
name p
value x
string(1) "x"
name p
value y
string(2) "xy"
name q
value z
string(1) "z"
name q
string(1) "z"
name arr
name k
value e
array(1) {
  ["k"]=>
  string(1) "e"
}
name arr
value f
array(2) {
  ["k"]=>
  string(1) "e"
  [0]=>
  string(1) "f"
}
class
name p
value g
string(1) "g"
name r
int(2)
name p
int(2)
value l1
value l2
name p
name q
string(2) "l1"
string(2) "l2"
value h
value i
string(1) "i"
value j
string(1) "j"
name nope
value n
Error: Access to undeclared static property C::$nope
name nope
value n2
Error: Access to undeclared static property C::$nope
name p
value fn
string(2) "fn"
name q
value arrow
string(5) "arrow"
name p
value expr
string(5) "expr!"
name p
name q
value chain
chain
done
