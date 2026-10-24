--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SplHeap::__unserialize() inserts the stored elements onto the heap and refuses a bad payload with php's Exception
--FILE--
<?php
function spl_hu_try($c, $d) { $h = new $c; if ($h instanceof SplPriorityQueue) { $h->insert('z', 4); } else { $h->insert(4); }
  try { $h->__unserialize($d); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), $e->getPrevious() ? " <- " . $e->getPrevious()->getMessage() : "", " | "; }
  echo count($h), " "; if ($h->isCorrupted()) { echo "corrupted"; } else { foreach (clone $h as $k => $v) echo "$k=", json_encode($v), " "; } echo "\n"; }
spl_hu_try('SplMinHeap', [[], ['flags' => 0, 'heap_elements' => [3, 9, 1]]]);
spl_hu_try('SplMaxHeap', [[], ['flags' => 0, 'heap_elements' => [5 => 3, 'x' => 9]]]);
spl_hu_try('SplMinHeap', [[], ['flags' => 0, 'heap_elements' => [3]], 'extra']);
spl_hu_try('SplMinHeap', [[], ['flags' => 1, 'heap_elements' => [3]]]);
spl_hu_try('SplMinHeap', ['x', ['flags' => 0, 'heap_elements' => [3]]]);
spl_hu_try('SplMinHeap', [[], ['flags' => 0, 'heap_elements' => 'x']]);
spl_hu_try('SplMinHeap', [[], ['flags' => 0]]);
spl_hu_try('SplMinHeap', [1 => ['flags' => 0, 'heap_elements' => [1]], 0 => []]);
spl_hu_try('SplPriorityQueue', [[], ['flags' => 1, 'heap_elements' => [['data' => 'a', 'priority' => 9], ['priority' => 1, 'data' => 'b']]]]);
spl_hu_try('SplPriorityQueue', [[], ['flags' => 7, 'heap_elements' => [['data' => 'a', 'priority' => 9]]]]);
spl_hu_try('SplPriorityQueue', [[], ['flags' => 1, 'heap_elements' => [['data' => 'a', 'priority' => 9, 'x' => 1]]]]);
spl_hu_try('SplPriorityQueue', [[], ['flags' => 1, 'heap_elements' => [['data' => 'a', 'prio' => 9]]]]);
spl_hu_try('SplPriorityQueue', [[], ['flags' => 1, 'heap_elements' => [['data' => 'a', 'priority' => 9], 'bad', ['data' => 'c', 'priority' => 0]]]]);
spl_hu_try('SplPriorityQueue', [[], ['flags' => 0, 'heap_elements' => []]]);
class SplHuBadHeap extends SplMinHeap { public $m = 0; protected function compare($a, $b): int { if ($a == 7 || $b == 7) throw new Exception("cmp"); return parent::compare($a, $b); } }
spl_hu_try('SplHuBadHeap', [['m' => 5], ['flags' => 0, 'heap_elements' => [1, 7, 2]]]);
$spl_hu_b = new SplHuBadHeap; $spl_hu_b->__unserialize([['m' => 5], ['flags' => 0, 'heap_elements' => [1]]]); var_dump($spl_hu_b->m, count($spl_hu_b));
--EXPECT--
4 3=1 2=3 1=4 0=9 
3 2=9 1=4 0=3 
Exception: Invalid serialization data for SplMinHeap object | 1 0=4 
Exception: Invalid serialization data for SplMinHeap object | 1 0=4 
Exception: Invalid serialization data for SplMinHeap object | 1 0=4 
Exception: Invalid serialization data for SplMinHeap object | 1 0=4 
Exception: Invalid serialization data for SplMinHeap object | 1 0=4 
2 1=1 0=4 
3 2="a" 1="z" 0="b" 
2 1={"data":"a","priority":9} 0={"data":"z","priority":4} 
Exception: Invalid serialization data for SplPriorityQueue object | 1 0="z" 
Exception: Invalid serialization data for SplPriorityQueue object | 1 0="z" 
Exception: Invalid serialization data for SplPriorityQueue object | 2 1="a" 0="z" 
Exception: Invalid serialization data for SplPriorityQueue object | 1 0="z" 
Exception: Invalid serialization data for SplHuBadHeap object <- cmp | 3 corrupted
int(5)
int(1)
