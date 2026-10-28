--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A postfix ++ or -- after a prefix one over a variable is named where the expression ended
--FILE--
<?php
foreach ([
    '++ $j -- ;',
    '-- $j ++ ;',
    'f( ++ $j -- );',
    '$a = [ ++ $j -- ];',
    'for ( ; ; $i , ++ $j -- ) { }',
    'for ( ++ $j -- ; ; ) {}',
    'echo ++ $j --, 1;',
    '++ $a[0] -- ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$j = 1;
++$j; $j--;
echo $j, "\n";
--EXPECT--
"++ $j -- ;": syntax error, unexpected token "--" @1
"-- $j ++ ;": syntax error, unexpected token "++" @1
"f( ++ $j -- );": syntax error, unexpected token "--", expecting ")" @1
"$a = [ ++ $j -- ];": syntax error, unexpected token "--", expecting "]" @1
"for ( ; ; $i , ++ $j -- ) { }": syntax error, unexpected token "--", expecting ")" @1
"for ( ++ $j -- ; ; ) {}": syntax error, unexpected token "--", expecting ";" @1
"echo ++ $j --, 1;": syntax error, unexpected token "--", expecting "," or ";" @1
"++ $a[0] -- ;": syntax error, unexpected token "--" @1
1
