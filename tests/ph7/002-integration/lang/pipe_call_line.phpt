--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pipe calls its callable on the callable's own line
--FILE--
<?php
function thrower($x) { throw new Exception("from $x"); }
$id = fn($x) => $x;
$boom = fn($x) => throw new Exception("from $x");

$chains = [
    fn() => 1
        |> $id
        |> $boom
        |> $id,
    fn() => 2
        |> (fn($x)
            => throw new Exception("from $x")),
    fn() => 3
        |> thrower(
            ...
        ),
];
foreach ($chains as $chain) {
    try {
        $chain();
    } catch (Exception $e) {
        echo $e->getMessage(), ': called on line ', $e->getTrace()[0]['line'], "\n";
    }
}
?>
--EXPECT--
from 1: called on line 9
from 2: called on line 13
from 3: called on line 15
