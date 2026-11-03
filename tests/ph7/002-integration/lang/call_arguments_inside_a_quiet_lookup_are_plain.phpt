--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call inside ?? or isset() passes its arguments plainly: by reference binds, an undefined one warns
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function v($x) { return $x; }
function &fill(&$x) { $x = [1]; return $x; }
class O { public $p = null; function m($a) { return $this; } }
$o = new O;
var_dump(v($u1) ?? 'default');
var_dump(empty(v($u2)));
var_dump(isset($o->m($u3)->p));
var_dump($o->m($u4)?->p ?? 'default');
var_dump(fill($r1)[0] ?? 'default', $r1);
var_dump(isset(fill($r2)[0]), $r2);
var_dump(preg_match('/a/', 'a', $m) ?? 'default', $m);
var_dump(isset($undefined[$u5]));
--EXPECTF--

Warning: Undefined variable $u1 in %s on line 6
string(7) "default"

Warning: Undefined variable $u2 in %s on line 7
bool(true)

Warning: Undefined variable $u3 in %s on line 8
bool(false)

Warning: Undefined variable $u4 in %s on line 9
string(7) "default"
int(1)
array(1) {
  [0]=>
  int(1)
}
bool(true)
array(1) {
  [0]=>
  int(1)
}
int(1)
array(1) {
  [0]=>
  string(1) "a"
}

Warning: Undefined variable $u5 in %s on line 13
bool(false)
