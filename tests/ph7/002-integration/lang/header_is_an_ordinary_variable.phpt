--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
$_HEADER is an ordinary variable: local in a function, capturable, absent until assigned
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$_HEADER = ['g' => 1];
function f() { var_dump(isset($_HEADER)); $_HEADER = 'local'; return $_HEADER; }
var_dump(f(), $_HEADER);
$c = function () use ($_HEADER) { return $_HEADER; };
var_dump($c());
$a = fn() => $_HEADER;
var_dump($a());
function g() { global $_HEADER; return $_HEADER; }
var_dump(g());
var_dump(array_key_exists('_HEADER', $GLOBALS));
unset($_HEADER);
var_dump(array_key_exists('_HEADER', $GLOBALS));
function h() { return $GLOBALS['_HEADER'] ?? 'unset'; }
var_dump(h());
var_dump(compact('_HEADER'));
--EXPECTF--
bool(false)
string(5) "local"
array(1) {
  ["g"]=>
  int(1)
}
array(1) {
  ["g"]=>
  int(1)
}
array(1) {
  ["g"]=>
  int(1)
}
array(1) {
  ["g"]=>
  int(1)
}
bool(true)
bool(false)
string(5) "unset"

Warning: compact(): Undefined variable $_HEADER in %s on line 16
array(0) {
}
