--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A private(set) property holding an object binds a copy for an outside reference
--FILE--
<?php
class Node {}
class Holder {
    public private(set) Node $node;
    function __construct() { $this->node = new Node; }
}
function overwrite(&$v) { $v = "replaced"; }
$h = new Holder;
$alias = &$h->node;
$alias = "changed";
var_dump($h->node);
overwrite($h->node);
var_dump($h->node);
var_dump($alias);
--EXPECT--
object(Node)#2 (0) {
}
object(Node)#2 (0) {
}
string(7) "changed"
