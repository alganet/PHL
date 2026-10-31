--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A too-few-arguments error's trace lists the arguments that were passed
--INI--
zend.exception_ignore_args=0
zend.exception_string_param_max_len=15
--FILE--
<?php
/* A call with too few arguments is php's ArgumentCountError, raised inside the
 * callee once the passed arguments are in place -- so the callee's frame in
 * the trace lists what was passed: `f(1)`, not `f(NULL)`. Only a typed
 * parameter's check used to tell the trace that the arguments had moved. */
function t($f) {
  try { $f(); }
  catch (Throwable $e) { echo get_class($e), ": ", str_replace(__FILE__, 'F', $e->getMessage()), "\n", str_replace(__FILE__, 'F', $e->getTraceAsString()), "\n"; }
}
function f($a, $b) {}
function g(int $a, $b, $c) {}
function h($a, ...$rest) {}
function k($a, $b, $c = 3) {}
function gen($a, $b) { yield 1; }
class C { function m($a, $b) {} static function s($a, $b) {} }
t(fn() => f(1));
t(fn() => f());
t(fn() => g(5, 'x'));
t(fn() => h());
t(fn() => k('one'));
t(fn() => f(a: 1));
t(fn() => (new C)->m([1, 2]));
t(fn() => C::s(null));
t(fn() => (function($x, $y) {})(1.5));
t(fn() => gen(1)->current());
t(fn() => call_user_func('f', 7));
t(fn() => array_map(fn($p, $q) => 1, [1]));
--EXPECT--
ArgumentCountError: Too few arguments to function f(), 1 passed in F on line 16 and exactly 2 expected
#0 F(16): f(1)
#1 F(7): {closure:F:16}()
#2 F(16): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function f(), 0 passed in F on line 17 and exactly 2 expected
#0 F(17): f()
#1 F(7): {closure:F:17}()
#2 F(17): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function g(), 2 passed in F on line 18 and exactly 3 expected
#0 F(18): g(5, 'x')
#1 F(7): {closure:F:18}()
#2 F(18): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function h(), 0 passed in F on line 19 and exactly 1 expected
#0 F(19): h()
#1 F(7): {closure:F:19}()
#2 F(19): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function k(), 1 passed in F on line 20 and at least 2 expected
#0 F(20): k('one')
#1 F(7): {closure:F:20}()
#2 F(20): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function f(), 1 passed in F on line 21 and exactly 2 expected
#0 F(21): f(1)
#1 F(7): {closure:F:21}()
#2 F(21): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function C::m(), 1 passed in F on line 22 and exactly 2 expected
#0 F(22): C->m(Array)
#1 F(7): {closure:F:22}()
#2 F(22): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function C::s(), 1 passed in F on line 23 and exactly 2 expected
#0 F(23): C::s(NULL)
#1 F(7): {closure:F:23}()
#2 F(23): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function {closure:{closure:F:24}:24}(), 1 passed in F on line 24 and exactly 2 expected
#0 F(24): {closure:{closure:F:24}:24}(1.5)
#1 F(7): {closure:F:24}()
#2 F(24): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function gen(), 1 passed in F on line 25 and exactly 2 expected
#0 F(25): gen(1)
#1 F(7): {closure:F:25}()
#2 F(25): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function f(), 1 passed in F on line 26 and exactly 2 expected
#0 F(26): f(7)
#1 F(7): {closure:F:26}()
#2 F(26): t(Object(Closure))
#3 {main}
ArgumentCountError: Too few arguments to function {closure:{closure:F:27}:27}(), 1 passed and exactly 2 expected
#0 [internal function]: {closure:{closure:F:27}:27}(1)
#1 F(27): array_map(Object(Closure), Array)
#2 F(7): {closure:F:27}()
#3 F(27): t(Object(Closure))
#4 {main}
