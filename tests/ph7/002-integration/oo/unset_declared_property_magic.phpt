--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write to an unset declared property goes through the magic accessors
--FILE--
<?php
class T {
    public $p = 1;
    private $q = 2;
    function __get($n) { echo "__get $n\n"; return 'a'; }
    function __set($n, $v) { echo "__set $n = ", var_export($v, true), "\n"; }
    function dropQ() { unset($this->q); }
    function writeQ() { $this->q = 'inside'; }
}
class Keeps {
    public $p = 1;
    function __set($n, $v) { echo "__set $n\n"; $this->$n = $v; }
}
$o = new T;
unset($o->p);
$o->p = 5;          // __set: the declared slot stays undefined
$o->p .= 'b';       // __get then __set
$o->p ??= 'c';      // __get answers 'a', no assignment
$o->dropQ();
$o->writeQ();       // from inside the class too
var_dump($o);
$k = new Keeps;
unset($k->p);
$k->p = 6;          // __set stores it back, inside its own guard
$k->p = 7;          // now a plain store again
var_dump($k);
?>
--EXPECT--
__set p = 5
__get p
__set p = 'ab'
__get p
__set q = 'inside'
object(T)#1 (0) {
}
__set p
object(Keeps)#2 (1) {
  ["p"]=>
  int(7)
}
