--TEST--
SplHeap sifts the way php's does: parent-first compares, a write lock compare() cannot get past, corruption after a throw
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
echo "-- compare() sees the parent first, the new element second\n";
$log = [];
class LMax extends SplMaxHeap { protected function compare($a, $b): int { $GLOBALS['log'][] = "$a:$b"; return parent::compare($a, $b); } }
$h = new LMax;
foreach ([3, 1, 4, 1, 5, 9, 2, 6] as $v) $h->insert($v);
echo implode(' ', $log), "\n";
$log = [];
echo $h->extract(), $h->extract(), " ", implode(' ', $log), "\n";

echo "-- writing to the heap from compare() is refused\n";
class Reenter extends SplMinHeap {
    public $what = null;
    protected function compare($a, $b): int {
        if ($f = $this->what) {
            $this->what = null;
            try { $f($this); } catch (RuntimeException $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
        }
        return parent::compare($a, $b);
    }
}
foreach (['insert' => fn($h) => $h->insert(0), 'extract' => fn($h) => $h->extract(), 'next' => fn($h) => $h->next(),
          'top' => fn($h) => print("top " . $h->top() . "\n"), 'count' => fn($h) => print("count " . count($h) . "\n"),
          'serialize' => fn($h) => serialize($h), '__unserialize' => fn($h) => $h->__unserialize([[], ['flags' => 0, 'heap_elements' => []]])] as $what => $f) {
    $h = new Reenter;
    $h->insert(5);
    $h->what = $f;
    $h->insert(3);
    echo "$what: count ", count($h), ", corrupted ", var_export($h->isCorrupted(), true), "\n";
}

echo "-- a throwing compare() corrupts the heap, the element still lands\n";
class Thrower extends SplPriorityQueue {
    public function compare($a, $b): int { if ($b == 2) throw new Exception('no'); return parent::compare($a, $b); }
}
$q = new Thrower;
$q->insert('a', 1);
try { $q->insert('b', 2); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
var_dump(count($q), $q->isCorrupted());
try { $q->top(); } catch (RuntimeException $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
-- compare() sees the parent first, the new element second
3:1 3:4 1:1 1:5 4:5 3:9 5:9 5:2 1:6 4:6 9:6
96 5:6 1:6 1:4 1:4 5:4 2:5 2:3 2:3
-- writing to the heap from compare() is refused
RuntimeException: Heap cannot be changed when it is already being modified.
insert: count 2, corrupted false
RuntimeException: Heap cannot be changed when it is already being modified.
extract: count 2, corrupted false
RuntimeException: Heap cannot be changed when it is already being modified.
next: count 2, corrupted false
top 5
top: count 2, corrupted false
count 1
count: count 2, corrupted false
RuntimeException: Cannot serialize heap while it is being modified.
serialize: count 2, corrupted false
RuntimeException: Heap cannot be changed when it is already being modified.
__unserialize: count 2, corrupted false
-- a throwing compare() corrupts the heap, the element still lands
caught no
int(2)
bool(true)
Heap is corrupted, heap properties are no longer ensured.
