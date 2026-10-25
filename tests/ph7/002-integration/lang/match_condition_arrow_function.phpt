--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function in a match condition keeps its own => and leaves the arm's
--FILE--
<?php
echo match (2) { fn() => 1, 2 => "two", default => "d" }, "\n";
echo match (2) { static fn() => 1, 2 => "two" }, "\n";
echo match (2) { fn(): int => 1, fn &($x) => 2, 2 => "two" }, "\n";
echo match (2) { fn() => fn() => 1, 2 => "two" }, "\n";
echo match ("x") { fn() => 1 => "closure", default => "default" }, "\n";
$f = match (1) { 1 => fn($x) => $x * 2, 2 => 0 };
echo $f(4), "\n";
echo match (1) { 1 => [fn() => 1, 2 => 3][2] }, "\n";
--EXPECT--
two
two
two
two
default
8
3
