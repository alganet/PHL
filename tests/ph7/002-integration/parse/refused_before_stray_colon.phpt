--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-ref source or a postfix step that takes no variable is named before a stray `:` after it
--FILE--
<?php
foreach ([
    'a ++ $i : ; if ( $i < 3 ) goto a ;',
    'a ++ :',
    '$s = & 1 $o :',
    '$x = $a ++ :',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"a ++ $i : ; if ( $i < 3 ) goto a ;": syntax error, unexpected token "++" @1
"a ++ :": syntax error, unexpected token "++" @1
"$s = & 1 $o :": syntax error, unexpected integer "1" @1
"$x = $a ++ :": syntax error, unexpected token ":" @1
