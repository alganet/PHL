--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use statement may import a type word as a bare name
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo $msg, "\n"; return true; });
foreach ([
    'use function int;',
    'use const self;',
    'use integer;',
    'use function A\{string, float};',
    'use boolean, double;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": compiled\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
The use statement with non-compound name 'int' has no effect
"use function int;": compiled
The use statement with non-compound name 'self' has no effect
"use const self;": compiled
The use statement with non-compound name 'integer' has no effect
"use integer;": compiled
"use function A\\{string, float};": compiled
The use statement with non-compound name 'boolean' has no effect
The use statement with non-compound name 'double' has no effect
"use boolean, double;": compiled
