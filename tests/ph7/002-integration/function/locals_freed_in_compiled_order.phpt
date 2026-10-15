--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A returning call frees its variables in php's compiled-variable order
--DESCRIPTION--
php gives a function's variables their slots as it compiles it -- parameters
first, then each name by first appearance in the source, a dead branch and a
catch body included -- and frees them in that order when the call returns,
which is the order their destructors run. An unset-and-reassigned variable
keeps its place; names the body never spells ($$n, extract()) come after.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "d{$this->n} "; } }
function f1($a, $b) { $c = new D(3); $d = new D(4); }
f1(new D(1), new D(2)); echo "| f1\n";
function f2() { $y = new D(1); $x = new D(2); }
f2(); echo "| f2\n";
function f3() { if (0) { $x = 1; } $y = new D(1); $x = new D(2); }
f3(); echo "| f3\n";
function f4($a) { $b = new D(2); $a = new D(3); }
f4(new D(1)); echo "| f4\n";
function f5() { $a = [new D(1)]; $b = new D(2); unset($a); $a = new D(3); }
f5(); echo "| f5\n";
function f6() { $x = new D(1); try { throw new Exception; } catch (Exception $e) {} $y = new D(2); }
f6(); echo "| f6\n";
function f7() { foreach ([new D(1), new D(2)] as $k => $v) {} $z = new D(3); }
f7(); echo "| f7\n";
function f8() { $b = new D(2); static $s; $a = new D(1); }
f8(); echo "| f8\n";
$fn = function ($p) { $q = new D(2); }; $fn(new D(1)); echo "| closure\n";
function f9() { $q = new D(1); $u = function () {}; $w = new D(2); }
f9(); echo "| f9\n";
function f10() { [$a, $b] = [new D(1), new D(2)]; $c = new D(3); }
f10(); echo "| f10\n";
function f11() { $v2 = new D(2); $n = "q"; $$n = 1; $v1 = new D(1); }
f11(); echo "| f11\n";
function g2() { $z = new D(3); try { throw new Exception('e'); } catch (Exception $ex) { $y = new D(4); } $a = new D(5); }
g2(); echo "| catch\n";
class M { function m($p) { $q = new D(2); $p2 = $p; $w = new D(3); } }
(new M)->m(new D(1)); echo "| method\n";
function g3() { $v20 = new D(20); for ($i = 1; $i <= 18; $i++) { ${"v$i"} = new D($i); } $v1 = new D(100); }
g3(); echo "| many dynamic\n";
function g4() { $a1 = new D(1); $a2 = new D(2); $a3 = new D(3); $a4 = new D(4); $a5 = new D(5); $a6 = new D(6); $a7 = new D(7); $a8 = new D(8); $a9 = new D(9); $a10 = new D(10); $a11 = new D(11); $a12 = new D(12); $a13 = new D(13); $a14 = new D(14); $a15 = new D(15); $a16 = new D(16); $a17 = new D(17); $a18 = new D(18); unset($a2); $a2 = new D(19); }
g4(); echo "| many\n";
function g5() { $b = new D(2); extract(['a' => new D(1)]); $c = new D(3); }
g5(); echo "| extract\n";
function g6() { $b = new D(2); $a = new D(1); $r = &$a; }
g6(); echo "| ref\n";
function gen() { $p = new D(2); $o = new D(1); yield 1; }
foreach (gen() as $_) {} echo "| generator\n";
function g7() { static $s; $t = new D(2); $s = new D(1); $u = new D(3); }
g7(); echo "| static\n";
function g9($x = null) { $x ??= new D(1); $y = [new D(2), new D(3)]; return 0; }
g9(); echo "| default\n";
function g2b() {
    $z = new D(3);
    try {
        throw new Exception('e');
    } catch (Exception $ex) {
        $y = new D(4);
    }
    $a = new D(5);
}
g2b(); echo "| catch multi-line\n";
function g3b() {
    $z = new D(3);
    try {
        $w = new D(1);
    } finally {
        $y = new D(4);
    }
    $a = new D(5);
}
g3b(); echo "| finally\n";
--EXPECT--
d1 d2 d3 d4 | f1
d1 d2 | f2
d2 d1 | f3
d1 d3 d2 | f4
d1 d3 d2 | f5
d1 d2 | f6
d1 d2 d3 | f7
d2 d1 | f8
d1 d2 | closure
d1 d2 | f9
d1 d2 d3 | f10
d2 d1 | f11
d3 d4 d5 | catch
d2 d1 d3 | method
d1 d20 d100 d2 d3 d4 d5 d6 d7 d8 d9 d10 d11 d12 d13 d14 d15 d16 d17 d18 | many dynamic
d2 d1 d19 d3 d4 d5 d6 d7 d8 d9 d10 d11 d12 d13 d14 d15 d16 d17 d18 | many
d2 d3 d1 | extract
d2 d1 | ref
d2 d1 | generator
d2 d3 | static
d1 d2 d3 | default
d3 d4 d5 | catch multi-line
d3 d1 d4 d5 | finally
d1 