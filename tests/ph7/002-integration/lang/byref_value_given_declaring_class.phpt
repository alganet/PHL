--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The by-reference value-given warning names the method's declaring class
--FILE--
<?php
set_error_handler(function ($no, $str) { echo preg_replace("/\\{closure:[^}]*\\}/", "{closure}", $str), "\n"; return true; });
class P { function cb(&$a) {} static function scb(&$a) {} }
class C extends P {}
$c = new C;
call_user_func_array([$c, 'cb'], [1]);
call_user_func_array(['C', 'scb'], [1]);
call_user_func([$c, 'cb'], 1);
call_user_func('C::scb', 1);
array_map([$c, 'cb'], [1]);
trait T { function tb(&$a) {} }
class U { use T; }
call_user_func_array([new U, 'tb'], [1]);
$f = new Fiber(function (&$x) {}); $f->start(1);
call_user_func_array(function (&$z) {}, [1]);
class Q { function __invoke(&$i) {} }
call_user_func_array(new Q, [1]);
--EXPECT--
P::cb(): Argument #1 ($a) must be passed by reference, value given
P::scb(): Argument #1 ($a) must be passed by reference, value given
P::cb(): Argument #1 ($a) must be passed by reference, value given
P::scb(): Argument #1 ($a) must be passed by reference, value given
P::cb(): Argument #1 ($a) must be passed by reference, value given
U::tb(): Argument #1 ($a) must be passed by reference, value given
{closure}(): Argument #1 ($x) must be passed by reference, value given
{closure}(): Argument #1 ($z) must be passed by reference, value given
Q::__invoke(): Argument #1 ($i) must be passed by reference, value given
