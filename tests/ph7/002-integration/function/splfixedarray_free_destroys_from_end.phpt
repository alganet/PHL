--TEST--
A freed SplFixedArray destroys its elements from the last one down
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class Noisy {
    function __construct(public string $n) {}
    function __destruct() { echo "destruct {$this->n}\n"; }
}
$a = new SplFixedArray(3);
for ($i = 0; $i < 3; $i++) $a[$i] = new Noisy("e$i");
echo "-- freeing the array\n";
$a = null;
echo "-- a copy still holding the elements keeps them\n";
$b = new SplFixedArray(2);
$b[0] = new Noisy("k0");
$b[1] = new Noisy("k1");
$copy = $b->toArray();
$b = null;
echo "array dropped\n";
$copy = null;
echo "done\n";
--EXPECT--
-- freeing the array
destruct e2
destruct e1
destruct e0
-- a copy still holding the elements keeps them
array dropped
destruct k0
destruct k1
done
