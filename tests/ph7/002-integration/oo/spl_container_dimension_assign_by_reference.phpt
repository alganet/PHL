--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Assigning an SPL container's dimension by reference binds the store or raises php's refusal
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$source = 1;

$object = new ArrayObject(['kept' => 0]);
$object['kept'] =& $source;
$object['fresh'] =& $source;
$source = 2;
var_dump($object['kept'], $object['fresh']);

$iterator = new ArrayIterator([]);
$iterator['k'] =& $source;
$source = 3;
foreach ($iterator as $key => $value) {
    echo "$key => $value\n";
}

$map = new WeakMap();
$owner = new stdClass();
$map[$owner] = 0;
$map[$owner] =& $source;
$source = 4;
var_dump($map[$owner]);

try {
    $map[new stdClass()] =& $source;
} catch (Error $e) {
    echo get_class($e), ": ", preg_replace('/#\d+/', '#N', $e->getMessage()), "\n";
}

$fixed = new SplFixedArray(1);
try {
    $fixed[0] =& $source;
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}

$storage = new SplObjectStorage();
try {
    $storage[new stdClass()] =& $source;
} catch (Exception $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
--EXPECTF--
int(2)
int(2)
k => 3
int(4)
Error: Object stdClass#N not contained in WeakMap

Notice: Indirect modification of overloaded element of SplFixedArray has no effect in %s on line 32
Error: Cannot assign by reference to an array dimension of an object
UnexpectedValueException: Object not found
