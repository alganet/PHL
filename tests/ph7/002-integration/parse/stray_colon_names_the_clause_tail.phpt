--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A colon no ternary or named argument takes is php's parse error with the clause's tail
--FILE--
<?php
foreach ([
    'echo 1 : 2;',
    '$x = 1 : 2;',
    'return 1 : 2;',
    '$a ? 1 : 2 : 3;',
    'if ($b:) {}',
    '$x = [1 : 2];',
    'for (;1 : 2;) {}',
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
"echo 1 : 2;": syntax error, unexpected token ":", expecting "," or ";" @1
"$x = 1 : 2;": syntax error, unexpected token ":" @1
"return 1 : 2;": syntax error, unexpected token ":", expecting ";" @1
"$a ? 1 : 2 : 3;": syntax error, unexpected token ":" @1
"if ($b:) {}": syntax error, unexpected token ":" @1
"$x = [1 : 2];": syntax error, unexpected token ":", expecting "]" @1
"for (;1 : 2;) {}": syntax error, unexpected token ":", expecting ";" @1
