--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Closure's __invoke reflects the signature of the function it wraps
--DESCRIPTION--
php's fabricated `__invoke` copies the wrapped function's parameter and
return information. A user closure with neither has none, so its export
prints no parameter block; a closure over a C builtin
(Closure::fromCallable('strlen')) reports that builtin's parameters and
return type, still as a moduleless internal method. Here the first printed
an empty block and the second was the class-level method, with nothing.
--FILE--
<?php
echo new ReflectionMethod(function () {}, '__invoke');
echo new ReflectionMethod(fn() => 1, '__invoke');
echo new ReflectionMethod(function (): int { return 1; }, '__invoke');
echo new ReflectionMethod(function (int $a, $b = 2): int { return 1; }, '__invoke');
echo new ReflectionMethod(Closure::fromCallable('strlen'), '__invoke');
echo new ReflectionMethod(Closure::fromCallable('time'), '__invoke');
$m = new ReflectionMethod(Closure::fromCallable('strlen'), '__invoke');
var_dump($m->getNumberOfParameters(), $m->getExtensionName(), $m->isInternal(), (string) $m->getReturnType());
var_dump($m->invoke(Closure::fromCallable('strlen'), 'abcd'));
--EXPECT--
Method [ <internal> public method __invoke ] {
}
Method [ <internal> public method __invoke ] {
}
Method [ <internal> public method __invoke ] {

  - Parameters [0] {
  }
  - Return [ int ]
}
Method [ <internal> public method __invoke ] {

  - Parameters [2] {
    Parameter #0 [ <required> int $a ]
    Parameter #1 [ <optional> $b = <default> ]
  }
  - Return [ int ]
}
Method [ <internal> public method __invoke ] {

  - Parameters [1] {
    Parameter #0 [ <required> string $string ]
  }
  - Return [ int ]
}
Method [ <internal> public method __invoke ] {

  - Parameters [0] {
  }
  - Return [ int ]
}
int(1)
bool(false)
bool(true)
string(3) "int"
int(4)
