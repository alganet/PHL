--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static initializer that recurses keeps the value the innermost call set
--FILE--
<?php
function depth($level) {
    static $deepest = $level < 3 ? depth($level + 1) : "reached $level";
    echo "level $level sees $deepest\n";
    return $level;
}
depth(0);
depth(7);

$walk = function ($n) use (&$walk) {
    static $first = $n < 2 ? $walk($n + 1) : "closure $n";
    return $first;
};
var_dump($walk(0));
--EXPECT--
level 3 sees reached 3
level 2 sees reached 3
level 1 sees reached 3
level 0 sees reached 3
level 7 sees reached 3
string(9) "closure 2"
