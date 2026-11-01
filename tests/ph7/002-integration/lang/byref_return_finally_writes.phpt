--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return sees what its finally writes into the variable
--FILE--
<?php
function &a() {
    try {
        return $x;
    } finally {
        $x = 2;
    }
}
var_dump(a());
$r = &a();
var_dump($r);
function &counter() {
    static $n = 1;
    try {
        return $n;
    } finally {
        $n = 10;
    }
}
$c = &counter();
var_dump($c);
$c = 99;
var_dump(counter());
function byValue() {
    $y = 1;
    try {
        return $y;
    } finally {
        $y = 2;
    }
}
var_dump(byValue());
--EXPECT--
int(2)
int(2)
int(10)
int(10)
int(1)
