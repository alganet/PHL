--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stdClass and __PHP_Incomplete_Class carry #[AllowDynamicProperties]
--FILE--
<?php
// php's stubs declare stdClass and __PHP_Incomplete_Class #[\AllowDynamicProperties].
foreach (['stdClass', '__PHP_Incomplete_Class'] as $c) {
    $a = (new ReflectionClass($c))->getAttributes();
    echo $c, ': ', count($a), "\n";
    foreach ($a as $x) {
        var_dump($x->getName(), $x->getArguments(), $x->getTarget() === Attribute::TARGET_CLASS, $x->isRepeated());
        var_dump(get_class($x->newInstance()));
    }
}
var_dump(count((new ReflectionClass('stdClass'))->getAttributes('AllowDynamicProperties')));
var_dump(count((new ReflectionClass('ArrayObject'))->getAttributes()));
// not inherited by a subclass's reflection
class S extends stdClass {}
var_dump(count((new ReflectionClass('S'))->getAttributes()));
$s = new S; $s->x = 1; var_dump($s->x);
echo new ReflectionClass('stdClass');
--EXPECT--
stdClass: 1
string(22) "AllowDynamicProperties"
array(0) {
}
bool(true)
bool(false)
string(22) "AllowDynamicProperties"
__PHP_Incomplete_Class: 1
string(22) "AllowDynamicProperties"
array(0) {
}
bool(true)
bool(false)
string(22) "AllowDynamicProperties"
int(1)
int(0)
int(0)
int(1)
Class [ <internal:Core> class stdClass ] {

  - Constants [0] {
  }

  - Static properties [0] {
  }

  - Static methods [0] {
  }

  - Properties [0] {
  }

  - Methods [0] {
  }
}
