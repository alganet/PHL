--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection writing a property that references a typed one names the reference
--FILE--
<?php
// Reflection writing a property that only REFERENCES a typed one refuses the
// way an assignment through the reference does.
class Test { public static $x; public static int $y = 2; public $a; public int $b = 1; }
$rc = new ReflectionClass('Test');
try { $rc->setStaticPropertyValue('y', 'foo'); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
Test::$x =& Test::$y;
try { $rc->setStaticPropertyValue('x', 'foo'); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
$rc->setStaticPropertyValue('x', '42');
var_dump(Test::$y);
$o = new Test; $o->a =& $o->b;
$rp = new ReflectionProperty('Test', 'a');
try { $rp->setValue($o, 'bar'); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { (new ReflectionProperty('Test', 'b'))->setValue($o, 'bar'); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
$rp->setValue($o, '7');
var_dump($o->b);
--EXPECT--
Cannot assign string to property Test::$y of type int
Cannot assign string to reference held by property Test::$y of type int
int(42)
Cannot assign string to reference held by property Test::$b of type int
Cannot assign string to property Test::$b of type int
int(7)
