--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
newLazyGhost() and the lazy queries refuse what php refuses: an internal class, invalid or SKIP_DESTRUCTOR options, an object of another class, and an initializer that returns a value
--FILE--
<?php
class E { public $a = 1; } class G {}
foreach ([
 fn() => (new ReflectionClass('ArrayObject'))->newLazyGhost(fn($o) => null),
 fn() => (new ReflectionClass('E'))->newLazyGhost(fn($o) => null, 99),
 fn() => (new ReflectionClass('E'))->newLazyGhost(fn($o) => null, ReflectionClass::SKIP_DESTRUCTOR),
 fn() => (new ReflectionClass('E'))->isUninitializedLazyObject(new G),
 fn() => (new ReflectionClass('E'))->initializeLazyObject(new G),
 fn() => var_dump((new ReflectionClass('E'))->isUninitializedLazyObject(new E)),
 fn() => var_dump((new ReflectionClass('E'))->initializeLazyObject(new E)),
 fn() => var_dump((new ReflectionClass('E'))->markLazyObjectAsInitialized(new E)),
 fn() => (new ReflectionClass('E'))->newLazyGhost(fn($o) => 5)->a,
 fn() => (new ReflectionProperty('E', 'a'))->skipLazyInitialization(new E),
 fn() => var_dump((new ReflectionProperty('E', 'a'))->isLazy(new E)),
 fn() => (new ReflectionClass('Closure'))->newLazyGhost(fn($o) => null),
 fn() => (new ReflectionClass('stdClass'))->newLazyGhost(fn($o) => null),
] as $i => $f) { try { $f(); echo "$i ok\n"; } catch (Throwable $e) { echo "$i ", get_class($e), ': ', $e->getMessage(), "\n"; } }

--EXPECT--
0 Error: Cannot make instance of internal class lazy: ArrayObject is internal
1 ReflectionException: ReflectionClass::newLazyGhost(): Argument #2 ($options) contains invalid flags
2 ReflectionException: ReflectionClass::newLazyGhost(): Argument #2 ($options) does not accept ReflectionClass::SKIP_DESTRUCTOR
3 TypeError: ReflectionClass::isUninitializedLazyObject(): Argument #1 ($object) must be of type E, G given
4 TypeError: ReflectionClass::initializeLazyObject(): Argument #1 ($object) must be of type E, G given
bool(false)
5 ok
object(E)#15 (1) {
  ["a"]=>
  int(1)
}
6 ok
object(E)#14 (1) {
  ["a"]=>
  int(1)
}
7 ok
8 TypeError: Lazy object initializer must return NULL or no value
9 ok
bool(false)
10 ok
11 Error: Cannot make instance of internal class lazy: Closure is internal
12 ok
