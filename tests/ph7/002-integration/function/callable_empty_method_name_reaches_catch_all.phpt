--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty method name in a callable is a name the catch-all answers
--FILE--
<?php
class Plain {
    public static function named() { return 'named'; }
}
class Magic {
    public static function __callStatic($name, $args) { return "static:[$name]"; }
    public function __call($name, $args) { return "instance:[$name]"; }
}

var_dump(is_callable('Magic::'), is_callable(['Magic', '']), is_callable([new Magic, '']));
var_dump(is_callable('Plain::'), is_callable('::named'), is_callable('Plain::named'));
var_dump(is_callable('Magic::named::more'));

var_dump(call_user_func('Magic::'));
var_dump(call_user_func(['Magic', '']));
var_dump(call_user_func([new Magic, '']));
$direct = 'Magic::';
var_dump($direct());
var_dump(array_map('Magic::', [1]));

try {
    call_user_func('Plain::');
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(false)
bool(false)
bool(true)
bool(false)
string(9) "static:[]"
string(9) "static:[]"
string(11) "instance:[]"
string(9) "static:[]"
array(1) {
  [0]=>
  string(9) "static:[]"
}
call_user_func(): Argument #1 ($callback) must be a valid callback, class Plain does not have a method ""
