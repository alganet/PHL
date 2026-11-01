--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A readonly property holding an object is fetched for writing as a copy
--FILE--
<?php
class Holder {
    public function __construct(public readonly object $obj) {}
}
$h = new Holder(new ArrayObject());
$h->obj[] = 'appended';
$h->obj['k'] = 'keyed';
echo json_encode($h->obj->getArrayCopy()), "\n";
$ref = &$h->obj;
$ref = 'replaced';
var_dump(get_class($h->obj));
function takes(&$x) { $x = 'set'; }
try {
    takes($h->obj);
    var_dump(get_class($h->obj));
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
class Scalar {
    public function __construct(public readonly array $list) {}
}
$s = new Scalar([1]);
try {
    $r = &$s->list;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
try {
    $s->list[] = 2;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
{"0":"appended","k":"keyed"}
string(11) "ArrayObject"
string(11) "ArrayObject"
Cannot indirectly modify readonly property Scalar::$list
Cannot indirectly modify readonly property Scalar::$list
