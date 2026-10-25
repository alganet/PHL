--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto naming a reserved word is refused at that word
--FILE--
<?php
foreach ([
    'goto goto lbl ; lbl : ;',
    'goto fn; fn:',
    'goto static;',
    'goto die;',
    'goto list;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
goto mixed;
echo "skipped\n";
mixed:
echo "done\n";
--EXPECT--
"goto goto lbl ; lbl : ;": syntax error, unexpected token "goto", expecting identifier @1
"goto fn; fn:": syntax error, unexpected token "fn", expecting identifier @1
"goto static;": syntax error, unexpected token "static", expecting identifier @1
"goto die;": syntax error, unexpected token "exit", expecting identifier @1
"goto list;": syntax error, unexpected token "list", expecting identifier @1
done
