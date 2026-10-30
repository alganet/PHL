--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A postfix `++` or `--` after an isset(), empty() or exit() call is php's error at the step: a construct call is never a variable
--FILE--
<?php
foreach ([
    'isset ( $b ) ++ ;',
    'empty ( $b ) -- ;',
    '$x = exit ( 1 ) ++ ;',
    'echo isset ( $b ) ++ ;',
    'f( empty ( $b ) -- );',
    '++ isset ( $b ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"isset ( $b ) ++ ;": syntax error, unexpected token "++"
"empty ( $b ) -- ;": syntax error, unexpected token "--"
"$x = exit ( 1 ) ++ ;": syntax error, unexpected token "++"
"echo isset ( $b ) ++ ;": syntax error, unexpected token "++", expecting "," or ";"
"f( empty ( $b ) -- );": syntax error, unexpected token "--", expecting ")"
"++ isset ( $b ) ;": syntax error, unexpected token "isset"
