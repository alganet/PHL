--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A loop's condition and step introduce their variables after the body's
--DESCRIPTION--
php compiles a while's condition after its body, and a for's step clause after
its body with the condition last; a compiled variable is numbered where the
compiler first meets it. This engine numbered the names in the order its parser
read them -- condition and step before the body -- so get_defined_vars() listed
them first and a returning function freed their values first.
--FILE--
<?php
/* php compiles a while's condition after its body, and a for's step clause after
 * its body with the condition last, so the names those clauses introduce are
 * numbered after the body's. That order is what get_defined_vars() lists and the
 * order a returning function frees its variables in. */
function w() {
    $i = 0;
    while (($c = $i) < 2) {
        $b = 1;
        $i++;
    }
    $z = 1;
    return array_keys(get_defined_vars());
}
function f() {
    for ($i = 0; ($c = $i) < 2; $s = $i, $i++) {
        $b = 1;
    }
    return array_keys(get_defined_vars());
}
function f_closure_step() {
    for ($i = 0; ($c = $i) < 1; $f = function () { return 1; }, $i++) { $b = 1; }
    return array_keys(get_defined_vars());
}
function nested() {
    $o = 0;
    while (($p = $o++) < 2) {
        $j = 0;
        while (($q = $j++) < 2) { $r = 1; }
    }
    return array_keys(get_defined_vars());
}
function do_while() {
    $i = 0;
    do { $b = 1; } while (($c = $i++) < 1);
    return array_keys(get_defined_vars());
}
class D { function __construct(public $n) {} function __destruct() { echo "~{$this->n} "; } }
function frees() {
    $i = 0;
    while (($c = new D('cond')) && $i++ < 1) { $b = new D('body'); }
}
foreach (['w', 'f', 'f_closure_step', 'nested', 'do_while'] as $fn) {
    echo "$fn: ", implode(',', $fn()), "\n";
}
frees();
echo "\n";
?>
--EXPECT--
w: i,b,c,z
f: i,b,s,c
f_closure_step: i,b,f,c
nested: o,j,r,q,p
do_while: i,b,c
~cond ~body ~cond 
