--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Directory can be neither cloned nor serialized
--FILE--
<?php
// A Directory stands for a live directory stream: php 8.5 refuses to copy
// it and refuses to serialize or unserialize one.
$d = dir(__DIR__);
$attempts = [
    'clone' => fn() => clone $d,
    'clone()' => fn() => clone($d),
    'serialize' => fn() => serialize($d),
    'serialize inside an array' => fn() => serialize(['dir' => $d]),
    'unserialize' => fn() => unserialize('O:9:"Directory":0:{}'),
];
foreach ($attempts as $label => $f) {
    try {
        $f();
        echo "$label: allowed\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
var_dump((new ReflectionClass(Directory::class))->isCloneable());
// the original still reads
var_dump(is_string($d->read()));
$d->close();
--EXPECT--
clone: Error: Trying to clone an uncloneable object of class Directory
clone(): Error: Trying to clone an uncloneable object of class Directory
serialize: Exception: Serialization of 'Directory' is not allowed
serialize inside an array: Exception: Serialization of 'Directory' is not allowed
unserialize: Exception: Unserialization of 'Directory' is not allowed
bool(false)
bool(true)
