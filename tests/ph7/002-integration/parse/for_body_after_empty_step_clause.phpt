--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in a for body with an empty step clause wants no clause's ;
--FILE--
<?php
foreach ([
    'for(;;) { if ($x $x) break; }',
    'for ( ; ; ) 1 if ( $x ) break;',
    'for ( ; ; ) { ; ( $x ) break 1 ; }',
    'for(;$i<1;) $x = 1 2;',
    'for($i=0;$i<1;$i++) { if ($x $x) break; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for(;;) { if ($x $x) break; }": syntax error, unexpected variable "$x" @1
"for ( ; ; ) 1 if ( $x ) break;": syntax error, unexpected token "if" @1
"for ( ; ; ) { ; ( $x ) break 1 ; }": syntax error, unexpected token "break" @1
"for(;$i<1;) $x = 1 2;": syntax error, unexpected integer "2" @1
"for($i=0;$i<1;$i++) { if ($x $x) break; }": syntax error, unexpected variable "$x" @1
