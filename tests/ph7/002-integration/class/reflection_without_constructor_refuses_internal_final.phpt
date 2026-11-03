--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
newInstanceWithoutConstructor() refuses a final internal class whose objects only its constructor makes valid
--FILE--
<?php
$names = ['Closure', 'Generator', 'Fiber', 'WeakMap', 'WeakReference', 'HashContext', 'Random\Randomizer',
          'Random\Engine\Mt19937', 'ReflectionReference', 'InternalIterator', 'Uri\Rfc3986\Uri',
          '__PHP_Incomplete_Class', 'SensitiveParameterValue', 'stdClass'];
foreach ($names as $name) {
    try {
        $o = (new ReflectionClass($name))->newInstanceWithoutConstructor();
        echo $name, ": ", get_class($o), "\n";
    } catch (Throwable $e) {
        echo $name, ": ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
Closure: ReflectionException: Class Closure is an internal class marked as final that cannot be instantiated without invoking its constructor
Generator: ReflectionException: Class Generator is an internal class marked as final that cannot be instantiated without invoking its constructor
Fiber: ReflectionException: Class Fiber is an internal class marked as final that cannot be instantiated without invoking its constructor
WeakMap: ReflectionException: Class WeakMap is an internal class marked as final that cannot be instantiated without invoking its constructor
WeakReference: ReflectionException: Class WeakReference is an internal class marked as final that cannot be instantiated without invoking its constructor
HashContext: ReflectionException: Class HashContext is an internal class marked as final that cannot be instantiated without invoking its constructor
Random\Randomizer: ReflectionException: Class Random\Randomizer is an internal class marked as final that cannot be instantiated without invoking its constructor
Random\Engine\Mt19937: ReflectionException: Class Random\Engine\Mt19937 is an internal class marked as final that cannot be instantiated without invoking its constructor
ReflectionReference: ReflectionException: Class ReflectionReference is an internal class marked as final that cannot be instantiated without invoking its constructor
InternalIterator: ReflectionException: Class InternalIterator is an internal class marked as final that cannot be instantiated without invoking its constructor
Uri\Rfc3986\Uri: ReflectionException: Class Uri\Rfc3986\Uri is an internal class marked as final that cannot be instantiated without invoking its constructor
__PHP_Incomplete_Class: ReflectionException: Class __PHP_Incomplete_Class is an internal class marked as final that cannot be instantiated without invoking its constructor
SensitiveParameterValue: SensitiveParameterValue
stdClass: stdClass
