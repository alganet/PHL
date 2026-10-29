--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A statement opening with `= &` names the `=` with the statement position's tail
--FILE--
<?php
foreach ([
    '= & $o;',
    'if (1): =& $o; endif;',
    'function f() { = & $o; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"= & $o;": syntax error, unexpected token "=", expecting end of file @1
"if (1): =& $o; endif;": syntax error, unexpected token "=", expecting "elseif" or "else" or "endif" @1
"function f() { = & $o; }": syntax error, unexpected token "=" @1
