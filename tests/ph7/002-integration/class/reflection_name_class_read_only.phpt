--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reflection object's name and class properties refuse a script's write
--FILE--
<?php
class Subject {
    public $prop;
    const K = 1;
    public function act($arg) {}
}
#[AllowDynamicProperties]
class MyMethod extends ReflectionMethod {
    public $note = 'mine';
}
$reflections = [
    new ReflectionClass('Subject'),
    new ReflectionMethod('Subject', 'act'),
    new ReflectionProperty('Subject', 'prop'),
    new ReflectionClassConstant('Subject', 'K'),
    new ReflectionParameter(['Subject', 'act'], 0),
    new ReflectionFunction('strlen'),
    new MyMethod('Subject', 'act'),
];
foreach ($reflections as $r) {
    foreach (['name', 'class'] as $field) {
        if (!property_exists($r, $field)) {
            continue;
        }
        try {
            $r->$field = 'changed';
            echo get_class($r), "::$field written\n";
        } catch (ReflectionException $e) {
            echo $e->getMessage(), "\n";
        }
    }
    try {
        [$r->name] = ['changed'];
    } catch (ReflectionException $e) {
        echo 'list(): ', $e->getMessage(), "\n";
    }
    echo '  still ', $r->name, "\n";
}
// the subclass's own property and a dynamic one are ordinary
$m = new MyMethod('Subject', 'act');
$m->note = 'changed';
$m->extra = 'added';
var_dump($m->note, $m->extra);
?>
--EXPECT--
Cannot set read-only property ReflectionClass::$name
list(): Cannot set read-only property ReflectionClass::$name
  still Subject
Cannot set read-only property ReflectionMethod::$name
Cannot set read-only property ReflectionMethod::$class
list(): Cannot set read-only property ReflectionMethod::$name
  still act
Cannot set read-only property ReflectionProperty::$name
Cannot set read-only property ReflectionProperty::$class
list(): Cannot set read-only property ReflectionProperty::$name
  still prop
Cannot set read-only property ReflectionClassConstant::$name
Cannot set read-only property ReflectionClassConstant::$class
list(): Cannot set read-only property ReflectionClassConstant::$name
  still K
Cannot set read-only property ReflectionParameter::$name
list(): Cannot set read-only property ReflectionParameter::$name
  still arg
Cannot set read-only property ReflectionFunction::$name
list(): Cannot set read-only property ReflectionFunction::$name
  still strlen
Cannot set read-only property MyMethod::$name
Cannot set read-only property MyMethod::$class
list(): Cannot set read-only property MyMethod::$name
  still act
string(7) "changed"
string(5) "added"
