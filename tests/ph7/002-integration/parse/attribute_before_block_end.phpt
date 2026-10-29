--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before an alternative syntax's closing word, or in a switch's case list, is php's parse error
--FILE--
<?php
foreach ([
    'foreach ($a as $v): #[A] endforeach;',
    'if (1): #[A] else: endif;',
    'switch (1): #[A] endswitch;',
    'switch (1) { case 1: #[A] case 2: }',
    'switch (1) { case 1: #[A] }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
if (1): #[A] function okf() { return "ok"; } endif;
echo okf(), "\n";
--EXPECT--
"foreach ($a as $v): #[A] endforeach;": syntax error, unexpected token "endforeach" @1
"if (1): #[A] else: endif;": syntax error, unexpected token "else" @1
"switch (1): #[A] endswitch;": syntax error, unexpected token "#[", expecting "endswitch" or "case" or "default" @1
"switch (1) { case 1: #[A] case 2: }": syntax error, unexpected token "case" @1
"switch (1) { case 1: #[A] }": syntax error, unexpected token "}" @1
ok
