--TEST--
SplFixedArray::setSize() from a destructor it runs is applied once the resize is over, and re-initialising meanwhile is refused
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class Noisy {
    public static ?SplFixedArray $arr = null;
    public static array $plan = [];
    function __construct(public string $n) {}
    function __destruct() {
        $a = self::$arr;
        echo "destruct {$this->n} (size ", $a ? $a->getSize() : '-', ")\n";
        if ($a && isset(self::$plan[$this->n])) {
            (self::$plan[$this->n])($a);
        }
    }
}
function fill(int $n): SplFixedArray {
    $a = new SplFixedArray($n);
    for ($i = 0; $i < $n; $i++) $a[$i] = new Noisy("e$i");
    return Noisy::$arr = $a;
}
echo "-- a clear destroys from the end, a shrink upwards\n";
$a = fill(3); $a->setSize(0); echo "size ", $a->getSize(), "\n";
$a = fill(4); $a->setSize(1); echo "size ", $a->getSize(), "\n";
echo "-- a setSize() inside is applied after, the last one wins\n";
Noisy::$plan = ['e2' => fn($a) => $a->setSize(6), 'e1' => fn($a) => $a->setSize(2)];
$a = fill(3); $a->setSize(0); echo "size ", $a->getSize(), "\n";
Noisy::$plan = ['e3' => fn($a) => $a->setSize(2)];
$a = fill(4); $a->setSize(2); echo "size ", $a->getSize(), "\n";
echo "-- an element write inside sees the new size\n";
Noisy::$plan = ['e2' => function ($a) { try { $a[2] = 'x'; } catch (RuntimeException $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } $a[0] = 'kept'; }];
$a = fill(3); $a->setSize(1); var_dump($a->toArray());
echo "-- re-initialising inside is refused\n";
Noisy::$plan = ['e0' => function ($a) { $a->__construct(9); $a->__unserialize([1, 2]); }];
$a = fill(1); $a->setSize(0); echo "size ", $a->getSize(), "\n";
Noisy::$plan = [];
Noisy::$arr = null;
echo "-- a second __construct() and __unserialize() on a live array are ignored\n";
$b = new SplFixedArray(2);
$b->__construct(5);
$b->__unserialize([7, 8, 9]);
var_dump($b->getSize(), $b->toArray());
$c = new SplFixedArray();
$c->__unserialize([7, 8]);
$c->__construct(5);
var_dump($c->toArray());
--EXPECT--
-- a clear destroys from the end, a shrink upwards
destruct e2 (size 0)
destruct e1 (size 0)
destruct e0 (size 0)
size 0
destruct e1 (size 1)
destruct e2 (size 1)
destruct e3 (size 1)
size 1
-- a setSize() inside is applied after, the last one wins
destruct e0 (size 3)
destruct e2 (size 0)
destruct e1 (size 0)
destruct e0 (size 0)
size 2
destruct e2 (size 2)
destruct e3 (size 2)
size 2
-- an element write inside sees the new size
destruct e1 (size 3)
destruct e0 (size 3)
destruct e1 (size 1)
destruct e2 (size 1)
OutOfBoundsException: Index invalid or out of range
destruct e0 (size 1)
array(1) {
  [0]=>
  string(4) "kept"
}
-- re-initialising inside is refused
destruct e0 (size 0)
size 0
-- a second __construct() and __unserialize() on a live array are ignored
int(2)
array(2) {
  [0]=>
  NULL
  [1]=>
  NULL
}
array(2) {
  [0]=>
  int(7)
  [1]=>
  int(8)
}
