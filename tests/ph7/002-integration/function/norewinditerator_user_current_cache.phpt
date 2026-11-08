--TEST--
NoRewindIterator reads a user inner's current() through php's per-position cache
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class UIt implements Iterator {
    private $i = 0;
    function __construct(private array $a) {}
    function rewind(): void { echo "rewind\n"; $this->i = 0; }
    function valid(): bool { return $this->i < count($this->a); }
    function current(): mixed { echo "current({$this->i})\n"; return $this->a[$this->i]; }
    function key(): mixed { echo "key\n"; return $this->i; }
    function next(): void { echo "next\n"; $this->i++; }
}
$u = new UIt(['a', 'b', 'c']);
$n = new NoRewindIterator($u);
var_dump($n->current(), $n->current(), $n->key());
$u->next();                 // behind the wrapper's back: its cache survives
var_dump($n->current());
$n->next();
var_dump($n->current());
$n->rewind();
var_dump($n->current());
echo "-- a native inner is read live\n";
$ai = new ArrayIterator([1, 2]);
$n2 = new NoRewindIterator($ai);
var_dump($n2->current());
$ai->next();
var_dump($n2->current());
class AIx extends ArrayIterator { function current(): mixed { echo "AIx::current\n"; return parent::current(); } }
$n3 = new NoRewindIterator(new AIx([7, 8]));
var_dump($n3->current(), $n3->current());
var_dump(count((array)$n3), get_object_vars($n3));
--EXPECT--
current(0)
key
string(1) "a"
string(1) "a"
int(0)
next
string(1) "a"
next
current(2)
string(1) "c"
string(1) "c"
-- a native inner is read live
int(1)
int(2)
AIx::current
int(7)
int(7)
int(0)
array(0) {
}
