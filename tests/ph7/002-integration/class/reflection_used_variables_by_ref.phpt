--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getClosureUsedVariables() hands a by-reference capture back as that reference
--FILE--
<?php
$n = 1; $m = 5;
$f = function () use (&$n, $m) { return $n; };
$vars = (new ReflectionFunction($f))->getClosureUsedVariables();
var_dump($vars);
$vars['n'] = 42;
var_dump($n, $f());
$vars['m'] = 7;
var_dump($m);
unset($vars);
var_dump($n);
--EXPECT--
array(2) {
  ["n"]=>
  &int(1)
  ["m"]=>
  int(5)
}
int(42)
int(42)
int(5)
int(42)
