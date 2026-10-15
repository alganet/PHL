--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write through $GLOBALS to a superglobal it does not list yet reaches the superglobal
--DESCRIPTION--
$GLOBALS['_SESSION'] before session_start() is the symbol-table entry that
$_SESSION reads, and the write puts it in the listing at the end.
--FILE--
<?php
$GLOBALS['_SESSION']['x'] = 1;
var_dump($_SESSION);
$GLOBALS['_ENV'] = ['e' => 2];
var_dump($_ENV['e'] ?? null);
function g() { var_dump($GLOBALS['_HEADER'] ?? 'no'); }
g();
echo implode(",", array_keys($GLOBALS)), "\n";
--EXPECT--
array(1) {
  ["x"]=>
  int(1)
}
int(2)
string(2) "no"
argv,argc,_GET,_POST,_COOKIE,_FILES,_SERVER,_ENV,_SESSION
