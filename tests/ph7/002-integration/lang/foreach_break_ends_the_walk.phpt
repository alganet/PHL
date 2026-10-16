--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach left by break or continue N releases what it was walking
--DESCRIPTION--
php frees a foreach's iterator where the loop is left (FE_FREE): a generator
left suspended runs its pending `finally` there, and an object only the
subject held is destroyed there -- for `break`, `break 2` and `continue 2`
out of an inner loop alike. Here the walk was released only when the whole
activation ended: unset() of the generator's variable did not end it, the
array's objects outlived the loop, and at the top level the `finally` never
ran at all -- so one that throws was never caught by the try around the loop.
--FILE--
<?php
function g($t) { try { yield 1; yield 2; } finally { echo "fin $t\n"; } }
class D { function __construct(public $n) {} function __destruct() { echo "D{$this->n} gone\n"; } }
function dd() { yield new D(1); yield 2; }
foreach (g('temp') as $v) { break; } echo "after temp\n";
$x = g('var'); foreach ($x as $v) { break; } echo "after var\n"; unset($x); echo "after unset\n";
foreach (dd() as $v) { break; } echo "after gen\n"; unset($v); echo "after unset v\n";
foreach ([new D(2)] as $v) { break; } echo "after array\n"; unset($v); echo "after unset v\n";
foreach (new ArrayIterator([new D(3)]) as $v) { break; } echo "after iterator\n"; unset($v); echo "after unset v\n";
foreach (g('outer') as $a) { foreach (g('inner') as $b) { break 2; } } echo "after break 2\n";
foreach ([1, 2] as $a) { foreach (g("inner-$a") as $b) { continue 2; } } echo "after continue 2\n";
function t() { try { yield 1; } finally { throw new Exception("from finally"); } }
try { foreach (t() as $v) { break; } echo "not here\n"; } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
foreach (g('alt') as $v): break; endforeach; echo "after endforeach\n";
function rec($n) { foreach (g("rec$n") as $v) { if ($n < 2) rec($n + 1); break; } echo "rec end $n\n"; } rec(0);
function gen2() { foreach (g('in-gen') as $v) { yield $v; break; } echo "gen2 after\n"; yield 10; }
foreach (gen2() as $x) echo "x=$x\n";
$arr = [1, 2, 3]; foreach ($arr as &$r) { if ($r == 2) break; } $r = 9; var_dump($arr);
echo "end\n";
--EXPECT--
fin temp
after temp
after var
fin var
after unset
after gen
D1 gone
after unset v
after array
D2 gone
after unset v
after iterator
D3 gone
after unset v
fin inner
fin outer
after break 2
fin inner-1
fin inner-2
after continue 2
caught from finally
fin alt
after endforeach
fin rec2
rec end 2
fin rec1
rec end 1
fin rec0
rec end 0
x=1
fin in-gen
gen2 after
x=10
array(3) {
  [0]=>
  int(1)
  [1]=>
  &int(9)
  [2]=>
  int(3)
}
end
