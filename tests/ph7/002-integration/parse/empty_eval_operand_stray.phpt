--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in empty() or eval() names nothing wanted, a call's or isset()'s wants its `)`
--FILE--
<?php
foreach ([
    'empty ( $e $e ) ;',
    'if (empty($a $b)) {}',
    '$x = eval("1" 2);',
    'isset ( $e $e ) ;',
    'f ( $e $e ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"empty ( $e $e ) ;": syntax error, unexpected variable "$e" @1
"if (empty($a $b)) {}": syntax error, unexpected variable "$b" @1
"$x = eval(\"1\" 2);": syntax error, unexpected integer "2" @1
"isset ( $e $e ) ;": syntax error, unexpected variable "$e", expecting ")" @1
"f ( $e $e ) ;": syntax error, unexpected variable "$e", expecting ")" @1
