--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side are php's parse error at the second, ahead of what follows
--FILE--
<?php
foreach ([
    '$a $b ? 1 : 2;',
    '$y = $a $z ? $b : 1;',
    '1 foreach ($a as $v) {}',
    'f($a) $b;',
    'echo ($a $b) ? 1 : 2;',
    '$a ? 1 2 : 3;',
    'echo $x ? 1 : 2 3;',
    'f($a $b);',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"$a $b ? 1 : 2;": syntax error, unexpected variable "$b" @1
"$y = $a $z ? $b : 1;": syntax error, unexpected variable "$z" @1
"1 foreach ($a as $v) {}": syntax error, unexpected token "foreach" @1
"f($a) $b;": syntax error, unexpected variable "$b" @1
"echo ($a $b) ? 1 : 2;": syntax error, unexpected variable "$b" @1
"$a ? 1 2 : 3;": syntax error, unexpected integer "2" @1
"echo $x ? 1 : 2 3;": syntax error, unexpected integer "3", expecting "," or ";" @1
"f($a $b);": syntax error, unexpected variable "$b", expecting ")" @1
