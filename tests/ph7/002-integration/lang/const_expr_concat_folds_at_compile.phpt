--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A literal . inside a constant expression is folded when the file compiles
--INI--
precision=14
--FILE--
<?php
// php folds a `.` whose two sides are literal into the string it makes while
// it compiles a constant expression, under the precision then in force; a side
// naming a constant leaves the node to run later.
const K = 1;
const G = 'g' . 0.1;
enum E: string { case A = 'e' . 0.1; }
class Q {
    const C = 'c' . 0.1;
    const D = 'd' . 0.1 . K;
    public $p = 'p' . 0.1;
    public $q = 0.1 . K;
    public static $s = 's' . (0.1 + 0.2);
}
function f($a = 'a' . 0.1, $b = 'b' . 0.1 . K, $c = 1 / 3, $d = 1.5 . 2.5) {
    static $st = 'st' . 0.7;
    return "$a|$b|$c|$d|$st";
}
ini_set('precision', 17);
echo G, '|', E::A->value, '|', Q::C, '|', Q::D, "\n";
$o = new Q;
echo $o->p, '|', $o->q, '|', Q::$s, "\n";
echo f(), "\n";
echo f('x'), "\n";
ini_set('precision', 14);
echo new ReflectionProperty('Q', 'p');
$r = new ReflectionFunction('f');
foreach ($r->getParameters() as $p) {
    echo $p->getName(), ' = ', var_export($p->getDefaultValue(), true), "\n";
}
?>
--EXPECT--
g0.1|e0.1|c0.1|d0.11
p0.1|0.100000000000000011|s0.3
a0.1|b0.11|0.33333333333333331|1.52.5|st0.7
x|b0.11|0.33333333333333331|1.52.5|st0.7
Property [ public $p = 'p0.1' ]
a = 'a0.1'
b = 'b0.11'
c = 0.3333333333333333
d = '1.52.5'
