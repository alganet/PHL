--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return is type-checked with what its finally left in the variable
--FILE--
<?php
function &counter(): int {
    $n = 0;
    try {
        return $n;
    } finally {
        $n = 'ten';
    }
}
function &kept(): int {
    $n = 1;
    try {
        return $n;
    } finally {
        $n = 2;
    }
}
try {
    $c = &counter();
    var_dump($c);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
$k = &kept();
var_dump($k);
--EXPECT--
counter(): Return value must be of type int, string returned
int(2)
