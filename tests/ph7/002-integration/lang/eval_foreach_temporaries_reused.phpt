--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of a foreach into a list or a property reuses its hidden names
--DESCRIPTION--
A foreach whose key or value target is a list, a keyed list or anything but a
plain variable steps into a hidden variable first, and each compile minted a
fresh name for it, numbered for the run, and a copy of the walked variable's
name: a unit compiled again grew by them (~180-650 B per compile), where php
keeps nothing. A hidden name no live code uses any more is taken again by the
next compile now, and the variable's name is the interned spelling.
--FILE--
<?php
$o = new stdClass;
$data = [[1, 2], [3, 4]];
$codes = [
    'list'       => 'foreach ([[1, 2]] as [$a, $b]) {}',
    'list()'     => 'foreach ([[1, 2]] as list($a, $b)) {}',
    'keyed'      => 'foreach ([["x" => 1]] as ["x" => $a]) {}',
    'property'   => 'foreach ([1] as $o->p) {}',
    'key target' => 'foreach (["k" => 1] as $o->k => $v) {}',
    'by-ref'     => 'foreach ($data as [&$a, $b]) {} unset($a);',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 4000;
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}

/* the loops still bind what they should, unit after unit */
$out = [];
eval('foreach ([[1, 2], [3, 4]] as [$a, $b]) { $out[] = $a + $b; }');
eval('foreach ([["x" => "p", "y" => "q"]] as ["x" => $x, "y" => $y]) { $out[] = $x . $y; }');
eval('foreach (["k1" => 5, "k2" => 6] as $o->key => $o->val) { $out[] = "$o->key=$o->val"; }');
eval('foreach ($data as [&$first, $second]) { $first *= 10; } unset($first);');
var_dump($out, $data);
function inner() {
    $r = [];
    foreach ([[7, [8]]] as [$p, [$q]]) { eval('foreach ([[1]] as [$z]) {}'); $r[] = $p + $q; }
    eval('foreach ([["n" => 9]] as ["n" => $n]) { $r[] = $n; }');
    return [$r, array_keys(get_defined_vars())];
}
var_dump(inner());
--EXPECT--
list: bounded
list(): bounded
keyed: bounded
property: bounded
key target: bounded
by-ref: bounded
array(5) {
  [0]=>
  int(3)
  [1]=>
  int(7)
  [2]=>
  string(2) "pq"
  [3]=>
  string(4) "k1=5"
  [4]=>
  string(4) "k2=6"
}
array(2) {
  [0]=>
  array(2) {
    [0]=>
    int(10)
    [1]=>
    int(2)
  }
  [1]=>
  array(2) {
    [0]=>
    int(30)
    [1]=>
    int(4)
  }
}
array(2) {
  [0]=>
  array(2) {
    [0]=>
    int(15)
    [1]=>
    int(9)
  }
  [1]=>
  array(5) {
    [0]=>
    string(1) "r"
    [1]=>
    string(1) "p"
    [2]=>
    string(1) "q"
    [3]=>
    string(1) "z"
    [4]=>
    string(1) "n"
  }
}
