--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__FUNCTION__ and __METHOD__ outside every function are the empty string
--FILE--
<?php
const TOP = __FUNCTION__;
class C {
    const A = __METHOD__;
    const B = __FUNCTION__;
    public $p = __METHOD__;
    public static $s = __FUNCTION__;
    function m() { return [__FUNCTION__, __METHOD__]; }
}
enum E: string {
    case A = __FUNCTION__ . 'a';
}
var_dump(__FUNCTION__, __METHOD__, TOP);
var_dump(C::A, C::B, (new C)->p, C::$s, E::A->value);
var_dump((new C)->m());
var_dump(eval('return __FUNCTION__;'));
function f() { return eval('return __FUNCTION__;'); }
var_dump(f());
?>
--EXPECT--
string(0) ""
string(0) ""
string(0) ""
string(0) ""
string(0) ""
string(0) ""
string(0) ""
string(1) "a"
array(2) {
  [0]=>
  string(1) "m"
  [1]=>
  string(4) "C::m"
}
string(0) ""
string(0) ""
