--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of unset() or of a nested list gives back the names it compiled
--DESCRIPTION--
unset($name) compiled a record of the name, and a nested list a fresh hidden
variable name for its source, on every compile, and nothing gave either back:
a unit compiled again grew by them for the rest of the run. The records go
with their unit now, and a hidden name no live code uses is taken again by the
next compile. The hidden variable is never one the program can see.
--FILE--
<?php
$codes = [
    'unset'       => '$u = 1; unset($u);',
    'unset many'  => '$u1 = $u2 = 1; unset($u1, $u2, $nope);',
    'by-ref list' => '$src = [1, [2, 3]]; [&$p, [$q, &$r]] = $src; unset($p, $r);',
    'nested list' => '[[$a, $b], [$c]] = [[1, 2], [3]];',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 4000;
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}
function scope() {
    eval('[[$x, $y], $z] = [[1, 2], 3];');
    $inner = function () { [[$k, $l]] = [[4, 5]]; return [$k, $l]; };
    eval('$w = 9; unset($w);');
    return [array_keys(get_defined_vars()), $inner()];
}
var_dump(scope());
var_dump(array_filter(array_keys(get_defined_vars()), fn ($k) => str_contains($k, '__')));
$s = [[1, 2], [3, 4]];
eval('[[$a1, &$b1], [$c1, $d1]] = $s;');
$b1 = 'changed';
var_dump($s[0][1]);
--EXPECT--
unset: bounded
unset many: bounded
by-ref list: bounded
nested list: bounded
array(2) {
  [0]=>
  array(4) {
    [0]=>
    string(5) "inner"
    [1]=>
    string(1) "x"
    [2]=>
    string(1) "y"
    [3]=>
    string(1) "z"
  }
  [1]=>
  array(2) {
    [0]=>
    int(4)
    [1]=>
    int(5)
  }
}
array(0) {
}
string(7) "changed"
