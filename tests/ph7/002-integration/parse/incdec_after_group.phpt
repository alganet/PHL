--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ++ or -- right after a group is named itself, not taken for the next operand's prefix
--FILE--
<?php
foreach ([
    '$v = ( $b ) ++ + 1;',
    '$y = $a ? ($b)++ : 1;',
    '++ ( $j ) -- ;',
    'f( ($b)++ );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = [1];
($a)[0]++;
echo $a[0], "\n";
--EXPECT--
"$v = ( $b ) ++ + 1;": syntax error, unexpected token "++" @1
"$y = $a ? ($b)++ : 1;": syntax error, unexpected token "++" @1
"++ ( $j ) -- ;": syntax error, unexpected token "--", expecting "->" or "?->" or "[" @1
"f( ($b)++ );": syntax error, unexpected token "++", expecting ")" @1
2
