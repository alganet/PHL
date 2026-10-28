--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty group before a stray colon is named at its own )
--FILE--
<?php
foreach ([
    'if ( ( ) : endif;',
    'if ( ( ) : elseif $a $b ) : else : endif ;',
    '$a = ( ) : 1;',
    '$a = 1 + ( ) : 2;',
    'if ( f( ) : endif;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if ( ( ) : endif;": syntax error, unexpected token ")" @1
"if ( ( ) : elseif $a $b ) : else : endif ;": syntax error, unexpected token ")" @1
"$a = ( ) : 1;": syntax error, unexpected token ")" @1
"$a = 1 + ( ) : 2;": syntax error, unexpected token ")" @1
"if ( f( ) : endif;": syntax error, unexpected token ":" @1
