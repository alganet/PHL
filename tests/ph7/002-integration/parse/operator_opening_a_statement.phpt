--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator no expression opens with, at the head of a statement, is php's parse error with the statement list's tail
--FILE--
<?php
foreach ([
    '= 5;', '=> 5;', ', $a;', '?-> b;', ':: b;', '? 1 : 2;', ': 1;', '* 2;', '&& 1;', '& $a;', '??= 1;',
    'function sof() { = 5; }',
    'if (1): = 5; endif;',
    'switch (1) { case 1: = 5; }',
    '- 1; + 1; ! 1; ~1; [1]; (int) 1;',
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
"= 5;": syntax error, unexpected token "=", expecting end of file @1
"=> 5;": syntax error, unexpected token "=>", expecting end of file @1
", $a;": syntax error, unexpected token ",", expecting end of file @1
"?-> b;": syntax error, unexpected token "?->", expecting end of file @1
":: b;": syntax error, unexpected token "::", expecting end of file @1
"? 1 : 2;": syntax error, unexpected token "?", expecting end of file @1
": 1;": syntax error, unexpected token ":", expecting end of file @1
"* 2;": syntax error, unexpected token "*", expecting end of file @1
"&& 1;": syntax error, unexpected token "&&", expecting end of file @1
"& $a;": syntax error, unexpected token "&", expecting end of file @1
"??= 1;": syntax error, unexpected token "??=", expecting end of file @1
"function sof() { = 5; }": syntax error, unexpected token "=" @1
"if (1): = 5; endif;": syntax error, unexpected token "=", expecting "elseif" or "else" or "endif" @1
"switch (1) { case 1: = 5; }": syntax error, unexpected token "=", expecting "case" or "default" or "}" @1
"- 1; + 1; ! 1; ~1; [1]; (int) 1;": ran
