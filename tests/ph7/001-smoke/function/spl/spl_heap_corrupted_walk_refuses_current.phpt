--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach or any internal walk over a corrupted heap refuses before handing out its top
--FILE--
<?php
class HctBad extends SplMinHeap { protected function compare($a, $b): int { if ($a == 7 || $b == 7) throw new Exception("cmp"); return parent::compare($a, $b); } }
$hct_h = new HctBad;
$hct_h->insert(1);
try { $hct_h->insert(7); } catch (Exception $e) { echo "insert: ", $e->getMessage(), "\n"; }
echo count($hct_h), " ", var_export($hct_h->isCorrupted(), true), "\n";
try { foreach ($hct_h as $hct_k => $hct_v) echo "$hct_k=$hct_v "; } catch (Throwable $e) { echo "foreach: ", $e->getMessage(), "\n"; }
try { foreach (clone $hct_h as $hct_v) echo $hct_v; } catch (Throwable $e) { echo "clone: ", $e->getMessage(), "\n"; }
function hct_gen($h) { yield from $h; }
try { foreach (hct_gen($hct_h) as $hct_v) echo $hct_v; } catch (Throwable $e) { echo "yield from: ", $e->getMessage(), "\n"; }
try { foreach (new IteratorIterator($hct_h) as $hct_v) echo $hct_v; } catch (Throwable $e) { echo "IteratorIterator: ", $e->getMessage(), "\n"; }
try { var_dump(iterator_to_array($hct_h)); } catch (Throwable $e) { echo "iterator_to_array: ", $e->getMessage(), "\n"; }
$hct_x = clone $hct_h;
try { $hct_x->rewind(); var_dump($hct_x->valid()); echo $hct_x->current(), "\n"; $hct_x->next(); } catch (Throwable $e) { echo "methods: ", $e->getMessage(), "\n"; }
$hct_q = new class extends SplPriorityQueue { public function compare($a, $b): int { throw new Exception("q"); } };
$hct_q->insert('a', 1);
try { $hct_q->insert('b', 2); } catch (Exception $e) {}
try { foreach ($hct_q as $hct_v) echo $hct_v; } catch (Throwable $e) { echo "queue: ", $e->getMessage(), "\n"; }
class HctCur extends SplMinHeap { function current(): mixed { echo "[current]"; return parent::current(); } protected function compare($a, $b): int { throw new Exception("x"); } }
$hct_o = new HctCur;
$hct_o->insert(1);
try { $hct_o->insert(2); } catch (Exception $e) {}
try { foreach ($hct_o as $hct_v) echo $hct_v; } catch (Throwable $e) { echo " current override: ", $e->getMessage(), "\n"; }
class HctNext extends SplMinHeap { function next(): void { echo "[next]"; parent::next(); } protected function compare($a, $b): int { throw new Exception("x"); } }
$hct_n = new HctNext;
$hct_n->insert(1);
try { $hct_n->insert(2); } catch (Exception $e) {}
try { foreach ($hct_n as $hct_v) echo $hct_v; } catch (Throwable $e) { echo " next override: ", $e->getMessage(), "\n"; }
--EXPECT--
insert: cmp
2 true
foreach: Heap is corrupted, heap properties are no longer ensured.
clone: Heap is corrupted, heap properties are no longer ensured.
yield from: Heap is corrupted, heap properties are no longer ensured.
IteratorIterator: Heap is corrupted, heap properties are no longer ensured.
iterator_to_array: Heap is corrupted, heap properties are no longer ensured.
bool(true)
1
methods: Heap is corrupted, heap properties are no longer ensured.
queue: Heap is corrupted, heap properties are no longer ensured.
[current]1 current override: Heap is corrupted, heap properties are no longer ensured.
1[next] next override: Heap is corrupted, heap properties are no longer ensured.
