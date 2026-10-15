--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A for() third clause's parse error wins over one in the loop body
--DESCRIPTION--
php parses the third clause where it is written, before the body it runs
after, so a token its parser cannot take there is the answer even when the
body is broken too. The clause's own `)` is what it wants.
--FILE--
<?php
foreach ([
    'for (;;1 2) { $x = ; }',
    'for ($i = 0; $i < 3; $i++ 2) { $x = ; }',
    'for (;;$a, $b 2) { $x = ; }',
    'for (;;f(1 2)) { $x = ; }',
    'for (;;$a +) { $x = ; }',
    'for (;;1 2): $x = ; endfor;',
    'for (;;$a) { $x = ; }',
    'for ($i = 0, $j = 0; $i < 2; $i++, $j++) { echo $i, $j; }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"for (;;1 2) { $x = ; }": syntax error, unexpected integer "2", expecting ")"
"for ($i = 0; $i < 3; $i++ 2) { $x = ; }": syntax error, unexpected integer "2", expecting ")"
"for (;;$a, $b 2) { $x = ; }": syntax error, unexpected integer "2", expecting ")"
"for (;;f(1 2)) { $x = ; }": syntax error, unexpected integer "2", expecting ")"
"for (;;$a +) { $x = ; }": syntax error, unexpected token ")"
"for (;;1 2): $x = ; endfor;": syntax error, unexpected integer "2", expecting ")"
"for (;;$a) { $x = ; }": syntax error, unexpected token ";"
0011"for ($i = 0, $j = 0; $i < 2; $i++, $j++) { echo $i, $j; }": ran
