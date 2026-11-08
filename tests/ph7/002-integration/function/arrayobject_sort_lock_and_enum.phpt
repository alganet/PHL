--TEST--
ArrayObject refuses an enum as its storage and refuses writes while one of its sorts is running
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=-1
--FILE--
<?php
enum E { case A; }
foreach (['ArrayObject', 'ArrayIterator'] as $cls) {
    try { new $cls(E::A); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
    $o = new $cls([3, 1, 2]);
    try { $o->exchangeArray(E::A); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
    $first = true;
    $o->uasort(function ($a, $b) use ($o, &$first) {
        if ($first) {
            $first = false;
            foreach ([fn() => $o[5] = 1, fn() => $o->offsetSet(6, 1), fn() => $o->append(7), function () use ($o) { unset($o[0]); },
                      fn() => $o->offsetUnset(1), fn() => $o->exchangeArray([9]), fn() => $o->__construct([8]),
                      fn() => $o->__unserialize([0, [1], []]), fn() => $o->unserialize('x:i:0;a:0:{};m:a:0:{}'),
                      fn() => $o[0], fn() => count($o), fn() => isset($o[1])] as $k => $f) {
                try { $r = $f(); echo "$k ok ", json_encode($r), "\n"; } catch (Throwable $e) { echo "$k ", get_class($e), ': ', $e->getMessage(), "\n"; }
            }
        }
        return $a <=> $b;
    });
    echo json_encode($o->getArrayCopy()), "\n";
    $o[] = 4;
    echo "after: ", count($o), "\n";
}
--EXPECTF--

Deprecated: ArrayObject::__construct(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants in %s on line 4
InvalidArgumentException: Enums are not compatible with ArrayObject

Deprecated: ArrayObject::exchangeArray(): Using an object as a backing array for ArrayObject is deprecated, as it allows violating class constraints and invariants in %s on line 6
InvalidArgumentException: Enums are not compatible with ArrayObject
0 Error: Modification of ArrayObject during sorting is prohibited
1 Error: Modification of ArrayObject during sorting is prohibited
2 Error: Modification of ArrayObject during sorting is prohibited
3 Error: Modification of ArrayObject during sorting is prohibited
4 Error: Modification of ArrayObject during sorting is prohibited
5 Error: Modification of ArrayObject during sorting is prohibited
6 Error: Modification of ArrayObject during sorting is prohibited
7 Error: Modification of ArrayObject during sorting is prohibited
8 Error: Modification of ArrayObject during sorting is prohibited
9 ok 3
10 ok 3
11 ok true
{"1":1,"2":2,"0":3}
after: 4

Deprecated: ArrayIterator::__construct(): Using an object as a backing array for ArrayIterator is deprecated, as it allows violating class constraints and invariants in %s on line 4
InvalidArgumentException: Enums are not compatible with ArrayIterator
Error: Call to undefined method ArrayIterator::exchangeArray()
0 Error: Modification of ArrayObject during sorting is prohibited
1 Error: Modification of ArrayObject during sorting is prohibited
2 Error: Modification of ArrayObject during sorting is prohibited
3 Error: Modification of ArrayObject during sorting is prohibited
4 Error: Modification of ArrayObject during sorting is prohibited
5 Error: Call to undefined method ArrayIterator::exchangeArray()
6 Error: Modification of ArrayObject during sorting is prohibited
7 Error: Modification of ArrayObject during sorting is prohibited
8 Error: Modification of ArrayObject during sorting is prohibited
9 ok 3
10 ok 3
11 ok true
{"1":1,"2":2,"0":3}
after: 4
