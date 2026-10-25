--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A (...) right after a member operator is named at its (, where the member's name belongs
--FILE--
<?php
foreach ([
    'static :: ( ... );',
    '$a -> ( ... );',
    '$a?->(...);',
    'A::(...);',
    '(...);',
    '$f = strlen(...); echo $f("abc"), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"static :: ( ... );": syntax error, unexpected token "(" @1
"$a -> ( ... );": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"$a?->(...);": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"A::(...);": syntax error, unexpected token "(" @1
"(...);": syntax error, unexpected token "..." @1
3
