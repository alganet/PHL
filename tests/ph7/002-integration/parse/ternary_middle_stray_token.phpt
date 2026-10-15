--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in a ternary's middle carries no "expecting" tail
--DESCRIPTION--
Between `?` and `:` php's parser still wants the `:` or an operator, too
many tokens for it to list, so a stray token there is named bare -- whatever
closes the statement, list or clause around it. In the else branch the
enclosing closer is what it wants again.
--FILE--
<?php
foreach ([
    'echo $x ? 1 2 : 3;',
    'return $x ? 1 2 : 3;',
    'f($x ? 1 2 : 3);',
    '$a = [$x ? 1 2 : 3];',
    'for (;$x ? 1 2 : 3;) {}',
    'for ($i = 0; $i < 3; $x ? 1 2 : 3) {}',
    'echo $x ? $y ? 1 2 : 3 : 4;',
    'echo $x ? 1 : 2 3;',
    'echo $x ?: 2 3;',
    '$y = $x ? 1 2 : 3;',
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
"echo $x ? 1 2 : 3;": syntax error, unexpected integer "2"
"return $x ? 1 2 : 3;": syntax error, unexpected integer "2"
"f($x ? 1 2 : 3);": syntax error, unexpected integer "2"
"$a = [$x ? 1 2 : 3];": syntax error, unexpected integer "2"
"for (;$x ? 1 2 : 3;) {}": syntax error, unexpected integer "2"
"for ($i = 0; $i < 3; $x ? 1 2 : 3) {}": syntax error, unexpected integer "2"
"echo $x ? $y ? 1 2 : 3 : 4;": syntax error, unexpected integer "2"
"echo $x ? 1 : 2 3;": syntax error, unexpected integer "3", expecting "," or ";"
"echo $x ?: 2 3;": syntax error, unexpected integer "3", expecting "," or ";"
"$y = $x ? 1 2 : 3;": syntax error, unexpected integer "2"
