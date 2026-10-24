--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case's value refusal is held until the parse ends, so a syntax error in the file wins
--DESCRIPTION--
php raises "must (not) have a value" when it compiles, after the whole file
parsed: a syntax error in that value, in a later member or later in the file is
what it reports instead.
--FILE--
<?php
foreach ([
    'enum EnA { case A = 1 2; }',
    'enum EnB: int { case A; case B = 1 2; }',
    'enum EnC { case A = 1; case B = 2 3; }',
    'enum EnD { case A = 1 2',
    'enum EnE { case A = 1; } echo 1 2;',
    'enum EnF: string { case A; } $x = ;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
var_dump(enum_exists('EnA', false), enum_exists('EnE', false));
?>
--EXPECT--
"enum EnA { case A = 1 2; }": syntax error, unexpected integer "2", expecting ";" @1
"enum EnB: int { case A; case B = 1 2; }": syntax error, unexpected integer "2", expecting ";" @1
"enum EnC { case A = 1; case B = 2 3; }": syntax error, unexpected integer "3", expecting ";" @1
"enum EnD { case A = 1 2": syntax error, unexpected integer "2", expecting ";" @1
"enum EnE { case A = 1; } echo 1 2;": syntax error, unexpected integer "2", expecting "," or ";" @1
"enum EnF: string { case A; } $x = ;": syntax error, unexpected token ";" @1
bool(false)
bool(false)
