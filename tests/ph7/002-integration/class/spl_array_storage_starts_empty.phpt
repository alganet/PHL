--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An ArrayObject or ArrayIterator whose constructor never ran holds an empty array
--FILE--
<?php
class Lazy extends ArrayObject {
    public function __construct() {}
}
print_r(new Lazy());
echo "\n";
foreach (['ArrayObject', 'ArrayIterator', 'RecursiveArrayIterator'] as $class) {
    $made = (new ReflectionClass($class))->newInstanceWithoutConstructor();
    print_r($made);
    echo "\n";
    var_dump(count($made), $made->getArrayCopy());
}
?>
--EXPECT--
Lazy Object
(
    [storage:ArrayObject:private] => Array
        (
        )

)

ArrayObject Object
(
    [storage:ArrayObject:private] => Array
        (
        )

)

int(0)
array(0) {
}
ArrayIterator Object
(
    [storage:ArrayIterator:private] => Array
        (
        )

)

int(0)
array(0) {
}
RecursiveArrayIterator Object
(
    [storage:ArrayIterator:private] => Array
        (
        )

)

int(0)
array(0) {
}
