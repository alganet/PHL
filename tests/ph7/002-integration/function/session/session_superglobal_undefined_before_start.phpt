--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
$_SESSION is undefined until a session starts or code writes it
--DESCRIPTION--
php has no $_SESSION before session_start(): isset() is false, a read warns
"Undefined global variable", and $GLOBALS does not list it. A write from any
scope defines it, which is what keeps the
`if (!isset($_SESSION)) session_start();` idiom working.
--INI--
session.gc_probability=0
--FILE--
<?php
ini_set('session.use_cookies', '0');
ini_set('session.save_path', sys_get_temp_dir());
ini_set('session.cache_limiter', '');
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
var_dump(empty($_SESSION), $_SESSION['a'] ?? 'd', isset($_SESSION['a']));
var_dump($GLOBALS['_SESSION'] ?? 'g', array_key_exists('_SESSION', $GLOBALS));
var_dump(session_unset(), session_status());
foreach ($_SESSION as $k => $v) {}
var_dump($_SESSION['b']);
try { var_dump(count($_SESSION)); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
if (!isset($_SESSION)) { var_dump(session_start()); }
$_SESSION['n'] = 1;
var_dump($_SESSION, isset($_SESSION));
session_destroy();
function g() { $r = &$_SESSION; $r['z'] = 2; }
g();
var_dump($_SESSION);
--EXPECT--
bool(true)
string(1) "d"
bool(false)
string(1) "g"
bool(false)
bool(false)
int(1)
[2] Undefined global variable $_SESSION
[2] foreach() argument must be of type array|object, null given
[2] Undefined global variable $_SESSION
[2] Trying to access array offset on null
NULL
[2] Undefined global variable $_SESSION
count(): Argument #1 ($value) must be of type Countable|array, null given
bool(true)
array(1) {
  ["n"]=>
  int(1)
}
bool(true)
array(2) {
  ["n"]=>
  int(1)
  ["z"]=>
  int(2)
}
