--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__FUNCTION__ and __METHOD__ in a parameter default name the function it belongs to
--DESCRIPTION--
A parameter default is compiled before the function body, but php resolves
__FUNCTION__ and __METHOD__ there to the function whose parameter it is:
the function, the method qualified by its class (a trait's by the trait), the
closure's {closure:...} name.
--FILE--
<?php
function f($a = __FUNCTION__, $b = __METHOD__, $c = __CLASS__) { var_dump($a, $b, $c); }
f();
class C { function m($a = __FUNCTION__, $b = __METHOD__, $c = __CLASS__) { var_dump($a, $b, $c); } static function s($a = __METHOD__) { var_dump($a); } }
(new C)->m(); C::s();
trait T { function t($a = __CLASS__, $b = __METHOD__, $c = __TRAIT__) { var_dump($a, $b, $c); } }
class D { use T; } (new D)->t();
$g = function ($a = __FUNCTION__, $b = __METHOD__) { var_dump(str_replace(__FILE__, "F", $a), str_replace(__FILE__, "F", $b)); }; $g();
function typed(string $s = __FUNCTION__) { var_dump($s); } typed();
--EXPECT--
string(1) "f"
string(1) "f"
string(0) ""
string(1) "m"
string(4) "C::m"
string(1) "C"
string(4) "C::s"
string(1) "D"
string(4) "T::t"
string(1) "T"
string(13) "{closure:F:8}"
string(13) "{closure:F:8}"
string(5) "typed"
