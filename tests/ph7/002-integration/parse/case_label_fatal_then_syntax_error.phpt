--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compile fatal held in a case label loses to a syntax error after the label
--FILE--
<?php
foreach ([
    'switch ( $x ) { case yield 1 : case : echo 1 ; }',
    'switch ( $x ) { case yield 1 ; case 2 $x ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"switch ( $x ) { case yield 1 : case : echo 1 ; }": syntax error, unexpected token ":" @1
"switch ( $x ) { case yield 1 ; case 2 $x ; }": syntax error, unexpected variable "$x" @1
