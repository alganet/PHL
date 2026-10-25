--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An alternative-syntax if refuses a braced or bare branch after a `:` one, and the reverse
--FILE--
<?php
foreach ([
    'if ($a): else else: endif;',
    'if ($a): else 1: endif;',
    'if ($a): elseif ($b) else: endif;',
    'if ($a): elseif ($b) echo 1; endif;',
    'if ($a) {} else else {}',
    'if ($a): else: else: endif;',
    'if ($a): else: elseif (1): endif;',
    'if ($a): echo 1; else echo 2; endif;',
    'if (1) {} else: echo 1; endif;',
    'if (1) echo 1; elseif (2): echo 2; endif;',
    'if (1): echo 1; elseif (2) { } endif;',
    'if (1): echo 1; else { } endif;',
    'if (1): else if (2): endif; endif;',
    'if (1) { echo "a"; } elseif (0) { } else if (0) { } else { } echo "\n";',
    'if (1): echo "b"; elseif (0): else: endif; echo "\n";',
    'if (0) echo 1; else if (1) echo "c"; else echo 3; echo "\n";',
    'while (0): if (1): else: endif; endwhile; echo "w\n";',
] as $src) {
    $a = $b = 0;
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if ($a): else else: endif;": syntax error, unexpected token "else", expecting ":" @1
"if ($a): else 1: endif;": syntax error, unexpected integer "1", expecting ":" @1
"if ($a): elseif ($b) else: endif;": syntax error, unexpected token "else", expecting ":" @1
"if ($a): elseif ($b) echo 1; endif;": syntax error, unexpected token "echo", expecting ":" @1
"if ($a) {} else else {}": syntax error, unexpected token "else" @1
"if ($a): else: else: endif;": syntax error, unexpected token "else" @1
"if ($a): else: elseif (1): endif;": syntax error, unexpected token "elseif" @1
"if ($a): echo 1; else echo 2; endif;": syntax error, unexpected token "echo", expecting ":" @1
"if (1) {} else: echo 1; endif;": syntax error, unexpected token ":" @1
"if (1) echo 1; elseif (2): echo 2; endif;": syntax error, unexpected token ":" @1
"if (1): echo 1; elseif (2) { } endif;": syntax error, unexpected token "{", expecting ":" @1
"if (1): echo 1; else { } endif;": syntax error, unexpected token "{", expecting ":" @1
"if (1): else if (2): endif; endif;": syntax error, unexpected token "if", expecting ":" @1
a
b
c
w
