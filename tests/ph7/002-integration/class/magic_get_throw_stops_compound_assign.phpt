--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A __get that throws during a compound assignment ends it before any property is made
--FILE--
<?php
class Lazy {
    public function __get($name) {
        echo "__get($name)\n";
        throw new RuntimeException("no $name");
    }
}
$lazy = new Lazy;
foreach (['add' => fn() => $lazy->total += 1, 'concat' => fn() => $lazy->label .= 'x',
          'increment' => fn() => $lazy->count++, 'decrement' => fn() => --$lazy->count] as $label => $op) {
    try {
        $op();
        echo "not reached\n";
    } catch (RuntimeException $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
}
var_dump($lazy);
--EXPECT--
__get(total)
add: no total
__get(label)
concat: no label
__get(count)
increment: no count
__get(count)
decrement: no count
object(Lazy)#1 (0) {
}
