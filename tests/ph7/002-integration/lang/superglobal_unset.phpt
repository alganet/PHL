--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset() of a superglobal drops it until a write recreates it
--DESCRIPTION--
php removes the superglobal from its symbol table, from any scope and also
through unset($GLOBALS['_POST']): isset() is false, a read warns "Undefined
global variable", and a write recreates it, last in $GLOBALS. A reference
taken before keeps the old array.
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
$_GET['a'] = 1;
unset($_GET);
var_dump(isset($_GET), $_GET ?? 'd', array_key_exists('_GET', $GLOBALS));
var_dump($_GET);
function f() { var_dump(isset($_GET)); $_GET['b'] = 2; }
f();
var_dump($_GET);
echo implode(",", array_keys($GLOBALS)), "\n";
unset($GLOBALS['_POST']);
var_dump(isset($_POST));
function g() { unset($_COOKIE); var_dump(isset($_COOKIE)); }
g();
var_dump(isset($_COOKIE));
$_SERVER = 5; var_dump($_SERVER);
unset($_SERVER); $r = &$_SERVER; $r = [7]; var_dump($_SERVER);
$_GET['a'] = 1;
$r = &$_GET;
unset($_GET);
var_dump($r, isset($_GET));
$_GET = 5;
var_dump($r, $_GET);
$copy = $_POST; $_POST['z'] = 1; unset($_POST); var_dump($copy);
function h() { return $_COOKIE; } $_COOKIE["c"] = 2; unset($_COOKIE); var_dump(@h());
--EXPECT--
bool(false)
string(1) "d"
bool(false)
[2] Undefined global variable $_GET
NULL
bool(false)
array(1) {
  ["b"]=>
  int(2)
}
argv,argc,_POST,_COOKIE,_FILES,_SERVER,_GET
bool(false)
bool(false)
bool(false)
int(5)
array(1) {
  [0]=>
  int(7)
}
array(2) {
  ["b"]=>
  int(2)
  ["a"]=>
  int(1)
}
bool(false)
array(2) {
  ["b"]=>
  int(2)
  ["a"]=>
  int(1)
}
int(5)
[2] Undefined global variable $_POST
NULL
[2] Undefined global variable $_COOKIE
NULL
