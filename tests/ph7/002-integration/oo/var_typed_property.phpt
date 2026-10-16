--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `var` property may declare a type
--DESCRIPTION--
`var` is the old spelling of `public`, and php's grammar takes a type after it as
after any property modifier -- `var int $x`, `var ?string $s`, a union, a DNF type
-- enforced like any typed property. This engine wanted the `$` straight after
`var` and answered a parse error for every typed one.
--FILE--
<?php
/* `var` is the old spelling of `public`, and php's grammar takes a TYPE after it
 * as after any property modifier: a typed `var` property is enforced like any
 * typed property. A modifier after `var` is still a parse error. */
class A {
    var int $count = 1;
    var ?string $name = null;
    var int|string $id = 'x';
    var array $list = [];
    var \ArrayObject $box;
    var (Countable&Traversable)|null $seq = null;
}
$a = new A;
var_dump($a->count, $a->name, $a->id, $a->list, $a->seq);
try {
    $a->count = 'many';
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
try {
    $a->box;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
echo (new ReflectionProperty('A', 'id'))->getType(), "\n";
foreach (['class B { var static $s; }', 'class C { var readonly int $r; }'] as $code) {
    try {
        eval($code);
    } catch (ParseError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
int(1)
NULL
string(1) "x"
array(0) {
}
NULL
Cannot assign string to property A::$count of type int
Typed property A::$box must not be accessed before initialization
string|int
syntax error, unexpected token "static", expecting variable
syntax error, unexpected token "readonly", expecting variable
