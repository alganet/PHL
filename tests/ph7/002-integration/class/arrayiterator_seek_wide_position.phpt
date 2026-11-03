--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ArrayIterator::seek() takes the whole int position, past 32 bits too
--FILE--
<?php
/* A position that only fits in 64 bits is out of range and named as given --
 * not truncated onto an element (4294967297 landing on index 1). */
$it = new ArrayIterator(['a' => 1, 'b' => 2, 'c' => 3]);
foreach ([PHP_INT_MAX, 4294967296, 4294967297, -4294967295, 2] as $pos) {
    try {
        $it->seek($pos);
        echo "$pos: ", $it->key(), "\n";
    } catch (OutOfBoundsException $e) {
        echo $e->getMessage(), "\n";
    }
}
try {
    foreach (new LimitIterator(new ArrayIterator([1, 2, 3]), PHP_INT_MAX, PHP_INT_MAX) as $v) {}
} catch (OutOfBoundsException $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
Seek position 9223372036854775807 is out of range
Seek position 4294967296 is out of range
Seek position 4294967297 is out of range
Seek position -4294967295 is out of range
2: c
Seek position 9223372036854775807 is out of range
