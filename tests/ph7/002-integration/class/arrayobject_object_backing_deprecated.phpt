--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object as ArrayObject or ArrayIterator storage is deprecated
--FILE--
<?php
// php 8.5 deprecates an OBJECT as ArrayObject's or ArrayIterator's backing store --
// every object, an ArrayObject included -- at the constructor and at
// exchangeArray(), naming the family of the instance being filled.
set_error_handler(function ($n, $s, $f, $l) { echo "[$n] $s\n"; return true; });
$o = new stdClass; $o->a = 1;
echo "1\n"; $x = new ArrayObject($o);
echo "2\n"; $x = new ArrayObject([1]);
echo "3\n"; $x = new ArrayObject(new ArrayObject([1]));
echo "4\n"; $x = new ArrayIterator($o);
echo "5\n"; $x = new ArrayIterator(new ArrayIterator([2]));
echo "6\n"; $y = new ArrayObject([]); $y->exchangeArray($o);
echo "7\n"; $y->exchangeArray(new ArrayObject([3]));
echo "8\n"; $x = new RecursiveArrayIterator($o);
echo "9\n"; class AO extends ArrayObject {} $x = new AO($o);
echo "10\n"; $x = new ArrayObject(new ArrayIterator([1]));
echo "11\n"; $x = new ArrayObject(new SplObjectStorage);
echo "12\n"; $x = (new ArrayObject([]))->exchangeArray([]); 
echo "13\n"; $x = new ArrayObject($o, 0, 'RecursiveArrayIterator');
echo "end\n";
set_error_handler(function ($n, $s) { throw new ErrorException($s); });
try { $c = new ArrayObject($o); echo "made ", count($c), "\n"; } catch (ErrorException $e) { echo "caught: ", $e->getMessage(), "\n"; }
--EXPECT--
1
[8192] ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
2
3
[8192] ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
4
[8192] ArrayIterator::__construct(): Using an object as a backing array for ArrayIterator is deprecated, as it allows violating class constraints and invariants
5
[8192] ArrayIterator::__construct(): Using an object as a backing array for ArrayIterator is deprecated, as it allows violating class constraints and invariants
6
[8192] ArrayObject::exchangeArray(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
7
[8192] ArrayObject::exchangeArray(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
8
[8192] ArrayIterator::__construct(): Using an object as a backing array for ArrayIterator is deprecated, as it allows violating class constraints and invariants
9
[8192] ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
10
[8192] ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
11
[8192] ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
12
13
[8192] ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
end
caught: ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants
