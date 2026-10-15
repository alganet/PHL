--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_defined_vars() lists a function's variables in php's compiled order
--DESCRIPTION--
php rebuilds a function's symbol table from its compiled variables, in the
order its compiler met them: the parameters as declared, then every name by
first appearance in the SOURCE -- an assignment's target before its value, a
branch that never ran included, a catch/static/global name where it is
written, a foreach value before its key -- and then the names the body never
spells. An unset-and-reassigned variable keeps its place.
--FILE--
<?php
function f1($a, $b) { $c = 1; $d = 2; return array_keys(get_defined_vars()); }
function f2() { $y = $x = 1; return array_keys(get_defined_vars()); }
function f3() { $t = 1; if (false) { $u = 2; } $v = 3; $u = 4; return array_keys(get_defined_vars()); }
function f4() { [$p, $q] = [1, 2]; $r = 3; return array_keys(get_defined_vars()); }
function f5() { foreach ([1] as $k => $v) {} $z = 1; return array_keys(get_defined_vars()); }
function f6() { $b = 1; unset($b); $a = 2; $b = 3; return array_keys(get_defined_vars()); }
function f7() { $n = 'dyn'; $$n = 1; $m = 2; return array_keys(get_defined_vars()); }
function f8() { $x = $y = $z = 0; return array_keys(get_defined_vars()); }
function f9() { $q = f(); $p = 1; return array_keys(get_defined_vars()); }
function f() { return 1; }
foreach (['f1', 'f2', 'f3', 'f4', 'f5', 'f6', 'f7', 'f8', 'f9'] as $fn) { echo $fn, ': ', implode(',', $fn === 'f1' ? f1(1, 2) : $fn()), "\n"; }
function k($f) { return implode(',', array_keys($f)); }
$a = 1;
$c1 = function ($p) use ($a) { $q = 2; return k(get_defined_vars()); };
echo "closure: ", $c1(1), "\n";
class M { function m($x) { $y = 1; return k(get_defined_vars()); } static function s() { $z = 1; return k(get_defined_vars()); } }
echo "method: ", (new M)->m(1), " static: ", M::s(), "\n";
function g2() { $src = [1, 2]; [$x, $y] = $src; return k(get_defined_vars()); }
function g3() { $arr = [[1, 2]]; foreach ($arr as [$m, $n]) {} return k(get_defined_vars()); }
function g4() { try { throw new Exception; } catch (Exception $e) { $after = 1; } return k(get_defined_vars()); }
function g5() { static $s = 1; $t = 2; return k(get_defined_vars()); }
function g6() { global $a; $l = 1; return k(get_defined_vars()); }
function g7() { $x = 1; $y = compact('x'); extract(['zz' => 1]); return k(get_defined_vars()); }
function g8() { if (rand(0, 0)) { $never = 1; } $w = 1; return k(get_defined_vars()); }
function g9($a, ...$rest) { $l = 1; return k(get_defined_vars()); }
foreach (['g2', 'g3', 'g4', 'g5', 'g6', 'g7', 'g8'] as $fn) echo "$fn: ", $fn(), "\n";
echo "g9: ", g9(1, 2, 3), "\n";
--EXPECT--
f1: a,b,c,d
f2: y,x
f3: t,u,v
f4: p,q,r
f5: v,k,z
f6: b,a
f7: n,m,dyn
f8: x,y,z
f9: q,p
closure: p,a,q
method: x,y static: z
g2: src,x,y
g3: arr,m,n
g4: e,after
g5: s,t
g6: a,l
g7: x,y,zz
g8: w
g9: a,rest,l
