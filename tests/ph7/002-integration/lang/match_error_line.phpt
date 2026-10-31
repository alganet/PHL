--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unhandled match value is refused on php's MATCH_ERROR line
--FILE--
<?php
function table($i) {
    return match ($i) {
        1 => 'one',
        2 => 'two',
    };
}
function single($i) {
    return match ($i) {
        1 => 'one',
    };
}
function computed($i, $a) {
    return match ($i) {
        $a => 'a',
        1.5 => 'float',
    };
}
foreach ([fn() => table(3), fn() => single(3), fn() => computed(3, 4)] as $f) {
    try {
        $f();
    } catch (\UnhandledMatchError $e) {
        echo 'line ', $e->getLine(), "\n";
    }
}
?>
--EXPECT--
line 3
line 10
line 16
