--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A finished generator keeps the closure it was called through until the generator goes
--FILE--
<?php
$factory = function () { yield 1; yield 2; };
$ref = WeakReference::create($factory);
$gen = $factory();
unset($factory);
foreach ($gen as $v) {}
var_dump($ref->get() instanceof Closure);
unset($gen);
var_dump($ref->get());

// Also when the body ended by throwing, or by returning before any yield.
$throws = function () { yield 1; throw new Exception('x'); };
$ref = WeakReference::create($throws);
$gen = $throws();
unset($throws);
try { foreach ($gen as $v) {} } catch (Exception $e) { echo "caught\n"; }
var_dump($ref->get() instanceof Closure);
unset($gen);
var_dump($ref->get());

$returns = function () { return 5; yield; };
$ref = WeakReference::create($returns);
$gen = $returns();
unset($returns);
var_dump($gen->getReturn() ?? null, $ref->get() instanceof Closure);
?>
--EXPECT--
bool(true)
NULL
caught
bool(true)
NULL
int(5)
bool(true)
