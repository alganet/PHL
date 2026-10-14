--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use statement's stray token is named whole, with the closer php's grammar wanted at that position
--FILE--
<?php
$codes = [
    'use A $x;',
    'use A B;',
    'use A as B $x;',
    'use A as "b";',
    'use function $f;',
    'use A, $b;',
    'use A\{B $x};',
    'use A\{B C};',
    'use A\{B, "c"};',
    'use A\{$x};',
    'use function A\{$x};',
    'use A\{B} $x;',
    "use A 'q';",
];
foreach ($codes as $code) {
    try {
        eval($code);
    } catch (ParseError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
syntax error, unexpected variable "$x", expecting "," or ";"
syntax error, unexpected identifier "B", expecting "," or ";"
syntax error, unexpected variable "$x", expecting "," or ";"
syntax error, unexpected double-quoted string "b", expecting identifier
syntax error, unexpected variable "$f", expecting identifier or fully qualified name or namespaced name
syntax error, unexpected variable "$b", expecting identifier or fully qualified name or namespaced name
syntax error, unexpected variable "$x", expecting "}"
syntax error, unexpected identifier "C", expecting "}"
syntax error, unexpected double-quoted string "c", expecting "}"
syntax error, unexpected variable "$x", expecting identifier or namespaced name or "function" or "const"
syntax error, unexpected variable "$x", expecting identifier or namespaced name
syntax error, unexpected variable "$x", expecting ";"
syntax error, unexpected single-quoted string "q", expecting "," or ";"
