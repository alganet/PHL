--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failing assert() writes an enum's backing type against its name
--INI--
zend.assertions=1
--FILE--
<?php
try {
    assert((function () {
        enum Suit : string { case Hearts = 'H'; }
        enum Bits: int { case One = 1 << 0; }
        return false;
    })());
} catch (AssertionError $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
assert((function () {
    enum Suit: string {
        case Hearts = 'H';
    }

    enum Bits: int {
        case One = 1 << 0;
    }

    return false;
})())
