--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An invalid callable naming a missing class asks the autoloader once
--FILE--
<?php
spl_autoload_register(function ($n) { echo "  autoload $n\n"; });
$a = [2, 1];
$calls = [
    'call_user_func' => fn() => call_user_func("UndefC::test"),
    'call_user_func_array' => fn() => call_user_func_array(["UndefC", "test"], []),
    'array_map' => fn() => array_map(["UndefC", "m"], [1]),
    'usort' => function () use ($a) { usort($a, "UndefC::cmp"); },
    'Closure::fromCallable' => fn() => Closure::fromCallable("UndefC::t"),
    'is_callable' => fn() => var_dump(is_callable("UndefC::test")),
];
foreach ($calls as $what => $call) {
    echo "$what\n";
    try { $call(); } catch (TypeError $e) { echo "  TypeError\n"; }
}
--EXPECT--
call_user_func
  autoload UndefC
  TypeError
call_user_func_array
  autoload UndefC
  TypeError
array_map
  autoload UndefC
  TypeError
usort
  autoload UndefC
  TypeError
Closure::fromCallable
  autoload UndefC
  TypeError
is_callable
  autoload UndefC
bool(false)
