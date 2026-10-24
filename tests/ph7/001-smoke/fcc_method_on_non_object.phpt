--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A first-class callable of a method on anything but an object is php's call Error at its creation
--FILE--
<?php
class FcnK { function m() { return 7; } static function s() { return 8; } }
foreach ([null, 5, "abc", [1], 1.5, true] as $fcn_v) {
    try { $g = $fcn_v->m(...); echo "made\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
$g = (new FcnK)->m(...); echo $g(), "\n";
$c = 'FcnK'; $g = $c::s(...); echo $g(), "\n";
try { $g = (new stdClass)->nope(...); } catch (Error $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
Error: Call to a member function m() on null
Error: Call to a member function m() on int
Error: Call to a member function m() on string
Error: Call to a member function m() on array
Error: Call to a member function m() on float
Error: Call to a member function m() on true
7
8
Call to undefined method stdClass::nope()
