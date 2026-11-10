--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto out of a foreach ends the walk at the jump: a generator runs its finally before the label, an array or iterator is released there
--FILE--
<?php
function g($n) { try { yield 1; yield 2; yield 3; } finally { echo "fin $n\n"; } }
foreach (g('top') as $a) { goto L0; }
L0: echo "L0\n";
// out of two
foreach (g('o1') as $a) { foreach (g('i1') as $b) { goto L1; } }
L1: echo "L1\n";
// out of inner only
foreach (g('o2') as $a) { foreach (g('i2') as $b) { goto L2; } L2: echo "L2 $a\n"; if ($a == 2) break; }
echo "after o2\n";
// backward within the same body
$i = 0;
foreach (g('s3') as $a) { back: $i++; if ($i < 3) goto back; echo "i=$i a=$a\n"; break; }
// from a catch body
foreach (g('c5') as $a) { try { throw new Exception; } catch (Exception $e) { goto L5; } }
L5: echo "L5\n";
// from a switch inside foreach
foreach (g('w6') as $a) { switch ($a) { case 1: goto L6; } }
L6: echo "L6\n";
// by-reference over an array with objects
class D { function __construct(public $n) {} function __destruct() { echo "D{$this->n}\n"; } }
function r() { $arr = [new D(1)]; foreach ($arr as &$v) { goto L7; } L7: echo "L7\n"; }
r();
function tmp() { foreach ([new D(2), new D(3)] as $v) { $v = null; goto L8; } L8: echo "L8\n"; }
tmp();
// iterator object
class It implements Iterator { private $i = 0; function current(): mixed { return $this->i; } function key(): mixed { return $this->i; } function next(): void { $this->i++; } function rewind(): void { $this->i = 0; } function valid(): bool { return $this->i < 3; } function __destruct() { echo "It gone\n"; } }
foreach (new It as $v) { goto L9; }
L9: echo "L9\n";
// inside a generator body
function outer() { foreach (g('gen') as $v) { yield $v; goto L10; } L10: yield 'after'; }
foreach (outer() as $v) echo "got $v\n";
echo "end\n";
--EXPECT--
fin top
L0
fin i1
fin o1
L1
fin i2
L2 1
fin i2
L2 2
fin o2
after o2
i=3 a=1
fin s3
fin c5
L5
fin w6
L6
L7
D1
D2
D3
L8
It gone
L9
got 1
fin gen
got after
end
