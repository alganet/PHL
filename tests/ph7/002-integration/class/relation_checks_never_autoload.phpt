--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
instanceof, type declarations, catch and the class argument of is_a() never autoload
--FILE--
<?php
spl_autoload_register(function ($name) { echo "autoload($name)\n"; });
$o = new stdClass;
$n = 'Missing2';
var_dump($o instanceof Missing1, $o instanceof $n, 5 instanceof Missing3);
var_dump(is_a($o, 'Missing4'), is_subclass_of($o, 'Missing5'), is_a('stdClass', 'Missing6', true));
var_dump(is_a('Loaded1', 'stdClass', true));      // the object-or-class argument IS autoloaded
function f(Missing7 $x) {}
function g(): Missing8 { return new stdClass; }
function h(Missing9|int $x) {}
class P { public Missing10 $p; }
foreach ([fn() => f($o), fn() => g(), fn() => h($o), function () use ($o) { $p = new P; $p->p = $o; }] as $call) {
    try { $call(); } catch (TypeError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
try {
    throw new Exception('x');
} catch (Missing11 $e) {
    echo "wrong catch\n";
} catch (Exception $e) {
    echo "caught without autoloading\n";
}
?>
--EXPECTF--
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
autoload(Loaded1)
bool(false)
TypeError: f(): Argument #1 ($x) must be of type Missing7, stdClass given, called in %s on line 12
TypeError: g(): Return value must be of type Missing8, stdClass returned
TypeError: h(): Argument #1 ($x) must be of type Missing9|int, stdClass given, called in %s on line 12
TypeError: Cannot assign stdClass to property P::$p of type Missing10
caught without autoloading
