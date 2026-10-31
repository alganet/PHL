--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DNF type names its class groups before its built-in types
--FILE--
<?php
interface A {} interface B {} interface C {} interface D {} interface X {}
$closures = [
    function (): int|(A&B) {},
    function (): int|(A&B)|null {},
    function (): X|(A&B)|int {},
    function (): string|(A&B)|X {},
    function (): true|(C&D)|float|(A&B) {},
    function (): (A&B)|iterable|int {},
];
foreach ($closures as $f) {
    echo (new ReflectionFunction($f))->getReturnType(), "\n";
}
function f(int|(A&B) $x) {}
try {
    f([]);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECTF--
(A&B)|int
(A&B)|int|null
X|(A&B)|int
(A&B)|X|string
(C&D)|(A&B)|float|true
(A&B)|Traversable|array|int
f(): Argument #1 ($x) must be of type (A&B)|int, array given, called in %s on line 16
