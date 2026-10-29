--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after an alternative syntax's end word is named wanting the ;
--FILE--
<?php
foreach ([
    'while ( 0 ) : endwhile #[A] ;',
    'if ( 0 ) : else : endif #[A] ;',
    'for ( ; 0 ; ) : endfor #[A] ;',
    'foreach ( [] as $v ) : endforeach #[A] ;',
    'switch ( 1 ) : endswitch #[A] ;',
    'declare ( ticks = 1 ) : enddeclare #[A] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"while ( 0 ) : endwhile #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
"if ( 0 ) : else : endif #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
"for ( ; 0 ; ) : endfor #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
"foreach ( [] as $v ) : endforeach #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
"switch ( 1 ) : endswitch #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
"declare ( ticks = 1 ) : enddeclare #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
