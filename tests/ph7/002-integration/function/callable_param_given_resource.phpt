--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A resource passed where a builtin takes a callback is refused as an invalid callback, not as a type
--FILE--
<?php
/* php checks a `callable` parameter with zend_is_callable, which names what
 * it was not given: "must be a valid callback, no array or string given" (and
 * for Closure::fromCallable, "Failed to create closure from callable: ...").
 * This engine's argument screen refused a resource first, as a ZPP type:
 * "must be of type callable, resource given". */
$cprRes = fopen('php://memory', 'r');
$cprList = [2, 1];
$cprCalls = [
    'array_map' => fn() => array_map($cprRes, [1]),
    'array_filter' => fn() => array_filter([1], $cprRes),
    'usort' => function () use ($cprRes, &$cprList) { usort($cprList, $cprRes); },
    'array_walk' => function () use ($cprRes, &$cprList) { array_walk($cprList, $cprRes); },
    'call_user_func' => fn() => call_user_func($cprRes),
    'call_user_func_array' => fn() => call_user_func_array($cprRes, []),
    'iterator_apply' => fn() => iterator_apply(new ArrayIterator([]), $cprRes),
    'preg_replace_callback' => fn() => preg_replace_callback('/a/', $cprRes, 'a'),
    'set_error_handler' => fn() => set_error_handler($cprRes),
    'spl_autoload_register' => fn() => spl_autoload_register($cprRes),
    'Closure::fromCallable' => fn() => Closure::fromCallable($cprRes),
];
foreach ($cprCalls as $cprName => $cprCall) {
    try {
        $cprCall();
        echo "$cprName: accepted\n";
    } catch (TypeError $cprErr) {
        echo $cprErr->getMessage(), "\n";
    }
}
var_dump(is_callable($cprRes));
?>
--EXPECT--
array_map(): Argument #1 ($callback) must be a valid callback or null, no array or string given
array_filter(): Argument #2 ($callback) must be a valid callback or null, no array or string given
usort(): Argument #2 ($callback) must be a valid callback, no array or string given
array_walk(): Argument #2 ($callback) must be a valid callback, no array or string given
call_user_func(): Argument #1 ($callback) must be a valid callback, no array or string given
call_user_func_array(): Argument #1 ($callback) must be a valid callback, no array or string given
iterator_apply(): Argument #2 ($callback) must be a valid callback, no array or string given
preg_replace_callback(): Argument #2 ($callback) must be a valid callback, no array or string given
set_error_handler(): Argument #1 ($callback) must be a valid callback or null, no array or string given
spl_autoload_register(): Argument #1 ($callback) must be a valid callback or null, no array or string given
Failed to create closure from callable: no array or string given
bool(false)
