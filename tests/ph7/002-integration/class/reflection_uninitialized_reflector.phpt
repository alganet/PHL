--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reflector built without its constructor refuses every method
--FILE--
<?php
// A reflector built without its constructor has no object behind it: every method but the
// constructor refuses, the way php's GET_REFLECTION_OBJECT does, through every call path.
$o = (new ReflectionClass('ReflectionClass'))->newInstanceWithoutConstructor();
try { echo $o->getName(), "\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { (new ReflectionMethod('ReflectionClass', 'getShortName'))->invoke($o); } catch (Error $e) { echo 'invoke: ', $e->getMessage(), "\n"; }
try { call_user_func([$o, 'isFinal']); } catch (Error $e) { echo 'cuf: ', $e->getMessage(), "\n"; }
class MyRC extends ReflectionClass { function __construct() {} }
try { (new MyRC)->getMethods(); } catch (Error $e) { echo 'sub: ', $e->getMessage(), "\n"; }
$k = (new ReflectionClass('ReflectionClassConstant'))->newInstanceWithoutConstructor();
try { $k->getName(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { $k->getValue(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
$t = (new ReflectionClass('ReflectionNamedType'))->newInstanceWithoutConstructor();
try { $t->getName(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
// normal reflectors are untouched
echo (new ReflectionClass('stdClass'))->getName(), ' ', (new ReflectionFunction('strlen'))->getNumberOfParameters(), ' ', (string)(new ReflectionFunction('strlen'))->getReturnType(), "\n";
foreach ((new ReflectionClass('ArrayObject'))->getMethods() as $m) { $m->getName(); $m->getParameters(); }
foreach ((new ReflectionClass('Exception'))->getProperties() as $p) { $p->getName(); }
echo "ok\n";
--EXPECT--
Internal error: Failed to retrieve the reflection object
invoke: Internal error: Failed to retrieve the reflection object
cuf: Internal error: Failed to retrieve the reflection object
sub: Internal error: Failed to retrieve the reflection object
Typed property ReflectionClassConstant::$name must not be accessed before initialization
Internal error: Failed to retrieve the reflection object
Internal error: Failed to retrieve the reflection object
stdClass 1 int
ok
