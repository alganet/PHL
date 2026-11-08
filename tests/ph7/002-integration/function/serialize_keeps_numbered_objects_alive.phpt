--TEST--
serialize() keeps the objects it numbered alive, so a temporary one's address is not reused
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=24575
--FILE--
<?php
// serialize() keeps every object it numbered alive until it is done, so a
// temporary one -- a clone serialized inside Serializable::serialize() -- is
// not freed and its address handed to the next one.
class Pair implements Serializable {
    public $inner;
    public function __construct($n) { $this->inner = new Item($n); }
    public function serialize() { return serialize(clone $this->inner); }
    public function unserialize($data) { $this->inner = unserialize($data); }
}
class Item {
    public $n;
    public function __construct($n) { $this->n = $n; }
}
$s = serialize([new Pair(1), new Pair(2), new Pair(3)]);
echo $s, "\n";
foreach (unserialize($s) as $p) {
    echo $p->inner->n, "\n";
}
--EXPECTF--
a:3:{i:0;C:4:"Pair":27:{O:4:"Item":1:{s:1:"n";i:1;}}i:1;C:4:"Pair":27:{O:4:"Item":1:{s:1:"n";i:2;}}i:2;C:4:"Pair":27:{O:4:"Item":1:{s:1:"n";i:3;}}}
1
2
3
