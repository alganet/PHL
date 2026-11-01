--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Writing through an uninitialized asymmetric-visibility property is an indirect modification
--FILE--
<?php
class Inner {
    public int $count = 1;
    public array $items = [];
}
class Outer {
    public private(set) Inner $inner;
    public protected(set) Inner $shared;
    public function fill() { $this->inner = new Inner; $this->inner->count = 5; }
}
$o = new Outer;
foreach ([
    'property write' => function () use ($o) { $o->inner->count = 2; },
    'dimension write' => function () use ($o) { $o->inner->items[] = 3; },
    'protected(set)' => function () use ($o) { $o->shared->count = 4; },
] as $what => $try) {
    try {
        $try();
        echo "$what: allowed\n";
    } catch (Error $e) {
        echo "$what: ", $e->getMessage(), "\n";
    }
}
$o->fill();
$o->inner->count = 7;
var_dump($o->inner->count);
--EXPECT--
property write: Cannot indirectly modify private(set) property Outer::$inner from global scope
dimension write: Cannot indirectly modify private(set) property Outer::$inner from global scope
protected(set): Cannot indirectly modify protected(set) property Outer::$shared from global scope
int(7)
