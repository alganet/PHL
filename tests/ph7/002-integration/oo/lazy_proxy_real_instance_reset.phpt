--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A proxy whose real instance was reset as lazy initializes it on access
--FILE--
<?php
class Obj {
    public function __construct(public string $name) {}
}
$r = new ReflectionClass(Obj::class);
$outer = new Obj('outer');
$r->resetAsLazyProxy($outer, function () use (&$middle) {
    echo "outer factory\n";
    $middle = new Obj('middle');
    return $middle;
});
$r->initializeLazyObject($outer);
$r->resetAsLazyProxy($middle, function () {
    echo "middle factory\n";
    return new Obj('inner');
});
var_dump($outer->name);
var_dump($middle->name);
$outer->name = 'written';
var_dump($middle->name);
--EXPECT--
outer factory
middle factory
string(5) "inner"
string(5) "inner"
string(7) "written"
