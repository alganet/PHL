--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The session encoder walks the keys it started with and writes each value as $_SESSION holds it then
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-live-' . getmypid();
@mkdir($dir);
session_save_path($dir);
ini_set('session.cache_limiter', '');
class Reset { function __serialize(): array { $_SESSION = []; return []; } }
class Add { function __serialize(): array { $_SESSION['late'] = 9; $_SESSION[7] = 1; return []; } }
class Del { function __serialize(): array { unset($_SESSION['b'], $_SESSION['c']); return ['d']; } }
class Slp { public $x = 1; function __sleep() { $_SESSION = ['z' => 1]; return ['x']; } }
session_start();
$_SESSION['Lz'] = new Reset;
$_SESSION[0] = 0;
$_SESSION[1] = 1;
var_dump(session_encode());
$_SESSION = ['a' => new Add, 'b' => 2, 3 => 3];
var_dump(session_encode(), array_keys($_SESSION));
$_SESSION = ['a' => new Del, 'b' => 2, 'c' => 3, 'e' => 4];
var_dump(session_encode(), array_keys($_SESSION));
$_SESSION = ['s' => new Slp, 1 => 'n', 'k' => 'v'];
var_dump(session_encode(), array_keys($_SESSION));
$_SESSION = ['s' => new Slp, 'k' => 'v'];
session_write_close();
session_start();
var_dump($_SESSION);
session_destroy();
array_map('unlink', glob("$dir/sess_*"));
rmdir($dir);
ob_end_flush();
--EXPECTF--

Warning: session_encode(): Skipping numeric key 0 in %s on line 15

Warning: session_encode(): Skipping numeric key 1 in %s on line 15
string(19) "Lz|O:5:"Reset":0:{}"

Warning: session_encode(): Skipping numeric key 3 in %s on line 17
string(22) "a|O:3:"Add":0:{}b|i:2;"
array(5) {
  [0]=>
  string(1) "a"
  [1]=>
  string(1) "b"
  [2]=>
  int(3)
  [3]=>
  string(4) "late"
  [4]=>
  int(7)
}
string(34) "a|O:3:"Del":1:{i:0;s:1:"d";}e|i:4;"
array(2) {
  [0]=>
  string(1) "a"
  [1]=>
  string(1) "e"
}

Warning: session_encode(): Skipping numeric key 1 in %s on line 21
string(28) "s|O:3:"Slp":1:{s:1:"x";i:1;}"
array(1) {
  [0]=>
  string(1) "z"
}
array(1) {
  ["s"]=>
  object(Slp)#1 (1) {
    ["x"]=>
    int(1)
  }
}
