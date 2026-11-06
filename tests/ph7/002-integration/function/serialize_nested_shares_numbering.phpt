--TEST--
A serialize() inside a Serializable's serialize() continues the outer numbering, so a cycle ends in r:
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
error_reporting=E_ALL & ~E_DEPRECATED
--FILE--
<?php
#[AllowDynamicProperties]
class Node implements Serializable {
    function serialize() { return serialize(get_object_vars($this)); }
    function unserialize($s) { foreach (unserialize($s) as $p => $v) { $this->$p = $v; } }
}
// A cycle through Serializable objects: the nested serialize() continues the
// outer numbering and writes the objects it has already seen as r:.
$a = new Node;
$a->b = new Node;
$a->b->back = $a;
$a->self = $a;
echo $s = serialize($a), "\n";
$b = unserialize($s);
var_dump($b->b->back === $b, $b->self === $b);
// __sleep() and __serialize() still serialize with a numbering of their own.
class Sleepy {
    public $x;
    function __sleep() { echo serialize([new stdClass, new stdClass]), "\n"; return ['x']; }
}
$o = new Sleepy;
$o->x = $o;
echo serialize([$o, $o]), "\n";
?>
--EXPECT--
C:4:"Node":66:{a:2:{s:1:"b";C:4:"Node":21:{a:1:{s:4:"back";r:1;}}s:4:"self";r:1;}}
bool(true)
bool(true)
a:2:{i:0;O:8:"stdClass":0:{}i:1;O:8:"stdClass":0:{}}
a:2:{i:0;O:6:"Sleepy":1:{s:1:"x";r:2;}i:1;r:2;}
