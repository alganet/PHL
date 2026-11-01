--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
isset() on an ArrayObject or WeakMap element holding null is false
--FILE--
<?php
$map = new WeakMap();
$key = new stdClass();
$map[$key] = null;
var_dump(isset($map[$key]), $map->offsetExists($key), count($map));
$map[$key] = 0;
var_dump(isset($map[$key]), $map->offsetExists($key));

$object = new ArrayObject(['null' => null, 'zero' => 0]);
var_dump(isset($object['null']), $object->offsetExists('null'));
var_dump(isset($object['zero']), isset($object['missing']));

$iterator = new ArrayIterator([null]);
var_dump(isset($iterator[0]), $iterator->offsetExists(0));

class Audited extends ArrayObject {
    public function offsetExists(mixed $key): bool {
        echo "asked\n";
        return parent::offsetExists($key);
    }
}
$audited = new Audited(['null' => null]);
var_dump(isset($audited['null']));
--EXPECT--
bool(false)
bool(false)
int(1)
bool(true)
bool(true)
bool(false)
bool(true)
bool(true)
bool(false)
bool(false)
bool(true)
asked
bool(true)
