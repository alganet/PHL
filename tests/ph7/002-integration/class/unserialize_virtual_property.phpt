--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() refuses a value for a virtual hooked property
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class T { public $v { get => 1; set { } } public $w { get => 2; } public $p = 1; }
var_dump(unserialize('O:1:"T":1:{s:1:"v";i:5;}'));
var_dump(unserialize('O:1:"T":2:{s:1:"p";i:3;s:1:"w";a:0:{}}'));
var_dump(unserialize('O:1:"T":1:{s:1:"p";i:3;}'));
--EXPECTF--

Warning: unserialize(): Cannot unserialize value for virtual property T::$v in %s on line 3

Warning: unserialize(): Error at offset 19 of 24 bytes in %s on line 3
bool(false)

Warning: unserialize(): Cannot unserialize value for virtual property T::$w in %s on line 4

Warning: unserialize(): Error at offset 31 of 38 bytes in %s on line 4
bool(false)
object(T)#1 (1) {
  ["p"]=>
  int(3)
}
