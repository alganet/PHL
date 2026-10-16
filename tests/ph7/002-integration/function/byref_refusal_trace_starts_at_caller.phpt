--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference refusal's trace starts at the caller, not the callee
--DESCRIPTION--
php refuses a non-variable for a by-reference parameter (and $GLOBALS) while
it SENDS the call's arguments, before the callee has a frame, so the Error's
trace starts at the function that made the call -- for a function, a named or
variadic parameter, a method, a static method and a closure alike.
--FILE--
<?php
function b(&$x) {}
function nb($a, &$x) {}
function v(&...$x) {}
class C { function m(&$x) {} static function s(&$x) {} }
$cl = function (&$x) {};
function show(callable $call) {
    try {
        $call();
    } catch (Error $e) {
        echo str_replace(__FILE__, 'F', $e->getMessage()), "\n";
        foreach ($e->getTrace() as $i => $frame) {
            echo "  #$i ", $frame['class'] ?? '', $frame['type'] ?? '', $frame['function'], "\n";
        }
    }
}
function run($cl) {
    show(fn() => b(1));
    show(fn() => nb(x: 1, a: 2));
    show(fn() => v(1));
    show(fn() => (new C)->m(1));
    show(fn() => C::s(1));
    show(fn() => $cl(1));
    show(fn() => b($GLOBALS));
}
run($cl);
--EXPECT--
b(): Argument #1 ($x) could not be passed by reference
  #0 {closure:run():18}
  #1 show
  #2 run
nb(): Argument #2 ($x) could not be passed by reference
  #0 {closure:run():19}
  #1 show
  #2 run
v(): Argument #1 could not be passed by reference
  #0 {closure:run():20}
  #1 show
  #2 run
C::m(): Argument #1 ($x) could not be passed by reference
  #0 {closure:run():21}
  #1 show
  #2 run
C::s(): Argument #1 ($x) could not be passed by reference
  #0 {closure:run():22}
  #1 show
  #2 run
{closure:F:6}(): Argument #1 ($x) could not be passed by reference
  #0 {closure:run():23}
  #1 show
  #2 run
b(): Argument #1 ($x) could not be passed by reference
  #0 {closure:run():24}
  #1 show
  #2 run
