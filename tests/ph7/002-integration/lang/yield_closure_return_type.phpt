--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure with a return type yielded, printed or thrown keeps its `:`, which no ternary owns
--FILE--
<?php
function g() {
    yield function (): int { return 1; };
    yield 'k' => function () use (&$x): ?int { return $x; };
    yield fn(): string => "arrow";
    $got = yield function &(): array { static $a = [3]; return $a; };
}
foreach (g() as $k => $f) {
    $v = $f();
    echo $k, ": ", is_array($v) ? implode(",", $v) : var_export($v, true), "\n";
}
$c = true;
echo $c ? print function (): int { return 1; } === null : 2, "\n";
--EXPECT--
0: 1
k: NULL
1: 'arrow'
2: 3
1
