--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fiber constructed twice is a FiberError
--FILE--
<?php
$fiber = new Fiber(function () { return 123; });
try { $fiber->__construct(function () { return 321; }); } catch (FiberError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $fiber->__construct('no_such_function'); } catch (TypeError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$fiber->start();
var_dump($fiber->getReturn());
--EXPECT--
FiberError: Cannot call constructor twice
TypeError: Fiber::__construct(): Argument #1 ($callback) must be a valid callback, function "no_such_function" not found or invalid function name
int(123)
