--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After a prefix `++` or `--` a word no variable opens with, or a number, is php's error at once
--FILE--
<?php
foreach ([
    '-- function $j ;',
    '++ fn $j ;',
    '-- static fn $j ;',
    '-- list $j ;',
    '$x = 1 + ++ match ( 1 ) { } ;',
    'f( -- isset ( $a ) );',
    '-- 1 $j ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
$i = 2; --$i; $a = [1]; ++$a[0]; echo $i, $a[0], "\n";
?>
--EXPECT--
"-- function $j ;": syntax error, unexpected token "function"
"++ fn $j ;": syntax error, unexpected token "fn"
"-- static fn $j ;": syntax error, unexpected token "fn", expecting "::"
"-- list $j ;": syntax error, unexpected token "list"
"$x = 1 + ++ match ( 1 ) { } ;": syntax error, unexpected token "match"
"f( -- isset ( $a ) );": syntax error, unexpected token "isset"
"-- 1 $j ;": syntax error, unexpected integer "1"
12
