--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's statics and its bound copy's take a slot that is handed out again once the closure goes, so making and dropping them does not grow memory; they still count as statics, and a by-reference static still destructures by reference
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
/* A closure's statics are its own and go with it; the slot each one took is
 * handed out again rather than the pool growing by one per closure. */
function grows($fn) {
    for ($i = 0; $i < 2000; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 20000; $i++) { $fn(); }
    return memory_get_usage() - $m > 8192 ? 'grows' : 'flat';
}
echo 'one static: ', grows(function () { $f = function () { static $a = 0; return ++$a; }; $f(); }), "\n";
echo 'three statics: ', grows(function () { $f = function () { static $a = 0, $b = [1], $c = 'c'; return ++$a; }; $f(); $f(); }), "\n";
echo 'static never reached: ', grows(function () { $f = function ($x) { if ($x) { static $a = 0; } return 1; }; $f(false); }), "\n";
echo 'bound copy: ', grows(function () { $f = function () { static $a = 0; return ++$a; }; $f(); $g = Closure::bind($f, null, null); $g(); }), "\n";

/* and they still behave as statics */
$mk = function () { return function () { static $n = 0; return ++$n; }; };
$f = $mk(); $g = $mk();
echo $f(), $f(), $f(), ' ', $g(), "\n";
$h = Closure::bind($f, null, null);
echo $h(), ' ', $f(), "\n";

/* a by-reference static, destructured after an earlier list source freed its slot */
[&$e] = (fn() => [1])();
unset($e);
$byref = function &() { static $a = [1, [2]]; return $a; };
[0 => &$x, 1 => [&$y]] = $byref();
$x = 10; $y = 20;
echo json_encode($byref()), "\n";
--EXPECT--
one static: flat
three statics: flat
static never reached: flat
bound copy: flat
123 1
4 4
[8] Attempting to set reference to non referenceable value
[10,[20]]
