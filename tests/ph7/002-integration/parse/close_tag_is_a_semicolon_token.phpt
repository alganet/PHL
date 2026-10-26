--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A close tag where a statement could not end is named as php's ";" token
--FILE--
<?php
foreach ([
    'if ($a): elseif ($b) ?>x<?php else: endif;',
    'if ($a): else ?>x<?php endif;',
    'switch ($a) ?>x<?php endswitch;',
    'function f( ?>x',
    'while ?>x',
    'if ($a): elseif ?>x',
    'if ($a): ?>x',
    'while ($a): ?>x',
    'if ($a): else: ?>x',
    'if ($a): ?>html<?php elseif ($b): ?>x<php else: endif;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
eval('if (true): ?>ok<?php endif;');
echo "\n";
--EXPECT--
"if ($a): elseif ($b) ?>x<?php else: endif;": syntax error, unexpected token ";", expecting ":" @1
"if ($a): else ?>x<?php endif;": syntax error, unexpected token ";", expecting ":" @1
"switch ($a) ?>x<?php endswitch;": syntax error, unexpected token ";", expecting ":" or "{" @1
"function f( ?>x": syntax error, unexpected token ";", expecting variable @1
"while ?>x": syntax error, unexpected token ";", expecting "(" @1
"if ($a): elseif ?>x": syntax error, unexpected token ";", expecting "(" @1
"if ($a): ?>x": syntax error, unexpected end of file, expecting "elseif" or "else" or "endif" @1
"while ($a): ?>x": syntax error, unexpected end of file @1
"if ($a): else: ?>x": syntax error, unexpected end of file @1
"if ($a): ?>html<?php elseif ($b): ?>x<php else: endif;": syntax error, unexpected end of file, expecting "elseif" or "else" or "endif" @1
ok
