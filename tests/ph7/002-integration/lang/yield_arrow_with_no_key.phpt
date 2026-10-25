--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `yield` with no key before a `=>` is a bare yield: an array entry's key, or php's parse error
--FILE--
<?php
function g1() { $a = [yield => 1]; var_dump($a); }
$g = g1(); var_dump($g->key(), $g->current()); $g->send("k");
function g2() { $a = [yield 1 => 2]; var_dump($a); }
$g = g2(); var_dump($g->key(), $g->current()); $g->send("s");
function g5() { $a = ["x" => yield, yield => "y"]; var_dump($a); }
$g = g5(); $g->send("p"); $g->send("q");
foreach ([
    '$v = yield => $v;',
    'function h1() { yield => 1; }',
    'function h2() { return yield => 1; }',
    'function h3() { echo yield => 1; }',
    'function h4() { $a[yield => 1]; }',
    'function h5() { f(1, yield => 1); }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
int(0)
NULL
array(1) {
  ["k"]=>
  int(1)
}
int(1)
int(2)
array(1) {
  [0]=>
  string(1) "s"
}
array(2) {
  ["x"]=>
  string(1) "p"
  ["q"]=>
  string(1) "y"
}
"$v = yield => $v;": syntax error, unexpected token "=>" @1
"function h1() { yield => 1; }": syntax error, unexpected token "=>" @1
"function h2() { return yield => 1; }": syntax error, unexpected token "=>", expecting ";" @1
"function h3() { echo yield => 1; }": syntax error, unexpected token "=>", expecting "," or ";" @1
"function h4() { $a[yield => 1]; }": syntax error, unexpected token "=>", expecting "]" @1
"function h5() { f(1, yield => 1); }": syntax error, unexpected token "=>", expecting ")" @1
