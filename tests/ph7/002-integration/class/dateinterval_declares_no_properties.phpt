--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateInterval declares no properties: its ten are the object's own, as dynamic ones are
--FILE--
<?php
$i = new DateInterval('P1Y2M3D');
$rc = new ReflectionClass('DateInterval');
var_dump(count($rc->getProperties()), $rc->hasProperty('y'), $rc->getDefaultProperties());
try { $rc->getProperty('y'); } catch (ReflectionException $e) { echo $e->getMessage(), "\n"; }
var_dump(get_class_vars('DateInterval'));
var_dump(property_exists('DateInterval', 'y'), property_exists($i, 'y'), property_exists($i, 'date_string'));
$ro = new ReflectionObject($i);
var_dump(count($ro->getProperties()), $ro->hasProperty('y'));
$p = new ReflectionProperty($i, 'y');
var_dump($p->getName(), $p->isDefault(), $p->getValue($i), $p->isPublic());
try { new ReflectionProperty('DateInterval', 'invert'); } catch (ReflectionException $e) { echo $e->getMessage(), "\n"; }
class MyI extends DateInterval { public $own = 1; }
$rm = new ReflectionClass('MyI');
var_dump(array_map(fn($p) => $p->getName(), $rm->getProperties()), $rm->hasProperty('d'), property_exists('MyI', 'd'));
var_dump(get_class_vars('MyI'));
$u = $rc->newInstanceWithoutConstructor();
var_dump(property_exists($u, 'y'), count((new ReflectionObject($u))->getProperties()));
unset($i->d);
var_dump(isset($i->d), $i->d);
--EXPECT--
int(0)
bool(false)
array(0) {
}
Property DateInterval::$y does not exist
array(0) {
}
bool(false)
bool(true)
bool(false)
int(10)
bool(true)
string(1) "y"
bool(false)
int(1)
bool(true)
Property DateInterval::$invert does not exist
array(1) {
  [0]=>
  string(3) "own"
}
bool(false)
bool(false)
array(1) {
  ["own"]=>
  int(1)
}
bool(false)
int(0)
bool(true)
int(3)
