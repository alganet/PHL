--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray `:` is named before a reference operator no operand opens after it
--FILE--
<?php
foreach ([
    '$s : = & $o -> p ;',
    '$s : =& $o;',
    '$x = $c ? 1 : =& $a;',
    'f(=& $a);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$s : = & $o -> p ;": syntax error, unexpected token ":" @1
"$s : =& $o;": syntax error, unexpected token ":" @1
"$x = $c ? 1 : =& $a;": syntax error, unexpected token "=" @1
"f(=& $a);": syntax error, unexpected token "=" @1
