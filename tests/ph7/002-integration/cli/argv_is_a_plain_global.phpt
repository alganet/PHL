--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
$argv is an ordinary global, not a superglobal
--DESCRIPTION--
A function sees $argv only through `global` or $GLOBALS, as php's $argv and
$argc are plain globals. getopt() still reads the script arguments.
--ARGS--
-x 1 --long=2
--FILE--
<?php
function f() { global $argv; return [count($argv), isset($argc)]; }
var_dump(f(), $_SERVER['argv'] === $argv, $argc, getopt("x:", ["long:"]));
$argv[] = 'z';
var_dump(getopt("x:"), $_SERVER['argc']);
--EXPECT--
array(2) {
  [0]=>
  int(4)
  [1]=>
  bool(false)
}
bool(true)
int(4)
array(2) {
  ["x"]=>
  string(1) "1"
  ["long"]=>
  string(1) "2"
}
array(1) {
  ["x"]=>
  string(1) "1"
}
int(4)
