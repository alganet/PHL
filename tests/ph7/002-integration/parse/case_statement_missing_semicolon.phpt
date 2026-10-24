--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A case-list statement with no semicolon before the next case is php's parse error at that keyword
--FILE--
<?php
foreach ([
    'switch (1) { case 1: break 2 default: echo 1; }',
    'switch (1) { case 1: echo 1 case 2: }',
    'switch (1) { case 1: echo 1 }',
    'switch (1): case 1: echo 1 endswitch;',
    'switch (1) { case 1: return 1 default: }',
    'switch (1) { case 1: $x = match(1) { default => 2 }; echo $x, "\n"; }',
    'class CsD { public $default = 4; } $o = new CsD; switch (1) { case 1: $default = 3; echo $default, $o->default, "\n"; break; }',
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
"switch (1) { case 1: break 2 default: echo 1; }": syntax error, unexpected token "default", expecting ";" @1
"switch (1) { case 1: echo 1 case 2: }": syntax error, unexpected token "case", expecting "," or ";" @1
"switch (1) { case 1: echo 1 }": syntax error, unexpected token "}", expecting "," or ";" @1
"switch (1): case 1: echo 1 endswitch;": syntax error, unexpected token "endswitch", expecting "," or ";" @1
"switch (1) { case 1: return 1 default: }": syntax error, unexpected token "default", expecting ";" @1
2
"switch (1) { case 1: $x = match(1) { default => 2 }; echo $x, \"\\n\"; }": ran
34
"class CsD { public $default = 4; } $o = new CsD; switch (1) { case 1: $default = 3; echo $default, $o->default, \"\\n\"; break; }": ran
