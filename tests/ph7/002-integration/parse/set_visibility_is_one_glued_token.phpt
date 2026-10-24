--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
public(set) is one token only written glued: spaced out it is a visibility and a parenthesized type
--FILE--
<?php
foreach ([
    'class AvA { public (set) $y; }',
    'class AvB { public /**/(set) $y; }',
    'class AvC { public function __construct(protected (set) int $y = 2) {} }',
    'class AvD { public(set) int $y = 0; PROTECTED(SET) string $z = ""; private(set) array $w = []; }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"class AvA { public (set) $y; }": syntax error, unexpected token ")", expecting token "&" @1
"class AvB { public \/**\/(set) $y; }": syntax error, unexpected token ")", expecting token "&" @1
"class AvC { public function __construct(protected (set) int $y = 2) {} }": syntax error, unexpected token ")", expecting token "&" @1
"class AvD { public(set) int $y = 0; PROTECTED(SET) string $z = \"\"; private(set) array $w = []; }": ran
