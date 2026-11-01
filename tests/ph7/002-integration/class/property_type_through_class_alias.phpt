--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A redeclared property may name its type through a class alias
--FILE--
<?php
class Original {}
class_alias('Original', 'Alias');
class Base {
    public Original $prop;
    public ?Original $maybe = null;
}
class Child extends Base {
    public Alias $prop;
    public ?Alias $maybe = null;
}
$c = new Child;
$c->prop = new Alias;
var_dump(get_class($c->prop), $c->maybe);
--EXPECT--
string(8) "Original"
NULL
