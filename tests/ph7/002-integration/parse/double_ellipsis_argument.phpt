--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unpacking followed by another ellipsis is php's parse error at the second one
--FILE--
<?php
foreach ([
    'f(... ...);',
    '$g = strlen(... ...);',
    '$g = $o->m(... ...);',
    '$g = strlen(...); echo $g("ab"), "\n";',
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
"f(... ...);": syntax error, unexpected token "..." @1
"$g = strlen(... ...);": syntax error, unexpected token "..." @1
"$g = $o->m(... ...);": syntax error, unexpected token "..." @1
2
"$g = strlen(...); echo $g(\"ab\"), \"\\n\";": ran
