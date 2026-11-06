--TEST--
array_replace_recursive() and array_merge_recursive() walk a tree deeper than 512 levels
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
// php has no nesting cap here: only its stack guard stops the walk
$a = [];
for ($i = 0; $i < 2000; $i++) {
    $a = ['k' => $a, 'n' => $i];
}
$r = array_replace_recursive($a, ['k' => ['n' => 'x']]);
var_dump($r['n'], $r['k']['n']);
$m = array_merge_recursive($a, $a);
$depth = 0;
for ($p = $m; isset($p['k']); $p = $p['k']) {
    $depth++;
}
var_dump($depth, $m['n']);
?>
--EXPECT--
int(1999)
string(1) "x"
int(2000)
array(2) {
  [0]=>
  int(1999)
  [1]=>
  int(1999)
}
