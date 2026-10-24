--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A clone shares a declared property a variable holds by reference with the original
--FILE--
<?php
class CltD { public $p = 1; public int $t = 2; private $q = 3; function &q() { return $this->q; } function q2() { return $this->q; } }
foreach ([false, true] as $clt_un) {
    foreach (['clone', 'original', 'variable'] as $clt_via) {
        $clt_o = new CltD;
        $clt_r = &$clt_o->p;
        $clt_c = clone $clt_o;
        if ($clt_un) unset($clt_r);
        if ($clt_via == 'clone') $clt_c->p = 'W';
        elseif ($clt_via == 'original') $clt_o->p = 'W';
        elseif ($clt_un) continue;
        else $clt_r = 'W';
        echo "unset=", (int)$clt_un, " via $clt_via: o=", json_encode($clt_o->p), " c=", json_encode($clt_c->p), "\n";
        unset($clt_r);
    }
}
$clt_o = new CltD;
$clt_t = &$clt_o->t;
$clt_q = &$clt_o->q();
$clt_c = clone $clt_o;
$clt_c->t = 9;
$clt_q = 'private';
echo $clt_o->t, ' ', $clt_c->q2(), "\n";
$clt_c2 = clone $clt_c;
unset($clt_c);
$clt_c2->t = 10;
echo $clt_o->t, $clt_t, "\n";
unset($clt_o, $clt_t, $clt_q);
$clt_c2->t = 11;
echo $clt_c2->t, "\n";
$clt_x = 5;
$clt_m = new CltD;
$clt_m->p = &$clt_x;
$clt_m2 = clone $clt_m;
$clt_m2->p = 6;
echo $clt_x, "\n";
--EXPECT--
unset=0 via clone: o="W" c="W"
unset=0 via original: o="W" c="W"
unset=0 via variable: o="W" c="W"
unset=1 via clone: o="W" c="W"
unset=1 via original: o="W" c="W"
9 private
1010
11
6
