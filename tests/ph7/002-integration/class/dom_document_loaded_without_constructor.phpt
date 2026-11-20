--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOMDocument whose constructor never ran answers its nodes once loadXML()/loadHTML() filled it
--FILE--
<?php
function fresh() { return (new ReflectionClass('DOMDocument'))->newInstanceWithoutConstructor(); }
$d = fresh(); $d->loadXML('<r><a>t</a></r>');
var_dump($d->documentElement->nodeName, $d->firstChild->nodeName, $d->documentElement->ownerDocument === $d, $d->getElementsByTagName('a')->length, $d->documentElement->firstChild->ownerDocument === $d);
$e = $d->createElement('z'); var_dump($e->ownerDocument === $d);
$h = fresh(); $h->loadHTML('<p>x</p>', LIBXML_NOERROR); var_dump($h->documentElement->nodeName);
class MyDoc extends DOMDocument { function __construct() {} }
$m = new MyDoc(); $m->loadXML('<q/>'); var_dump($m->documentElement->nodeName, get_class($m->documentElement->ownerDocument));
--EXPECT--
string(1) "r"
string(1) "r"
bool(true)
int(1)
bool(true)
bool(true)
string(4) "html"
string(1) "q"
string(5) "MyDoc"
