--TEST--
An autoloader the unserialize callback registered unserializes under php's serialize_lock
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=24575
--FILE--
<?php
// The lookup after unserialize_callback_func runs autoloaders under php's
// serialize_lock: an autoloader the callback registered unserializes with a
// table of its own, so `R:1;` there names nothing.
ini_set('unserialize_callback_func', 'declare_nothing');
function declare_nothing($class) {
    echo "callback for $class\n";
    spl_autoload_register(function ($name) {
        echo "autoload $name\n";
        var_dump(@unserialize('R:1;'));
    });
}
var_dump(unserialize('a:2:{i:0;i:42;i:1;O:7:"Missing":0:{}}'));
--EXPECTF--
callback for Missing
autoload Missing
bool(false)

Warning: unserialize(): Function declare_nothing() hasn't defined the class it was called for in %s on line 13
array(2) {
  [0]=>
  int(42)
  [1]=>
  object(__PHP_Incomplete_Class)#2 (1) {
    ["__PHP_Incomplete_Class_Name"]=>
    string(7) "Missing"
  }
}
