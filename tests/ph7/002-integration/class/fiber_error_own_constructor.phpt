--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
FiberError declares its own parameterless constructor, which refuses to run
--FILE--
<?php
// FiberError declares its own constructor: no parameters, and it refuses to
// run -- only the engine makes one, without calling any constructor at all.
try { new FiberError('x'); } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
$ctor = (new ReflectionClass('FiberError'))->getConstructor();
echo $ctor->class, '::', $ctor->name, ' params=', $ctor->getNumberOfParameters(), "\n";
echo new ReflectionMethod('FiberError', '__construct');
$fiber = new Fiber(function () {});
$fiber->start();
try { $fiber->resume(); } catch (FiberError $e) { echo get_class($e), ': ', $e->getMessage(), ' code=', $e->getCode(), "\n"; }
--EXPECT--
Error: The "FiberError" class is reserved for internal use and cannot be manually instantiated
FiberError::__construct params=0
Method [ <internal:Core, overwrites Error, ctor> public method __construct ] {

  - Parameters [0] {
  }
}
FiberError: Cannot resume a fiber that is not suspended code=0
