--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class with `extends` or `implements` inside a literal left open is read whole
--FILE--
<?php
foreach ([
    '[ new class ( 1 ) extends P implements Q { } ;',
    '[ new class extends P { } ;',
    '[ new class implements Q, R { } ;',
    '[ $a extends ;',
    '$x = [ new class extends ArrayObject { } ]; echo count($x), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ new class ( 1 ) extends P implements Q { } ;": syntax error, unexpected token ";", expecting "]" @1
"[ new class extends P { } ;": syntax error, unexpected token ";", expecting "]" @1
"[ new class implements Q, R { } ;": syntax error, unexpected token ";", expecting "]" @1
"[ $a extends ;": syntax error, unexpected token "extends", expecting "]" @1
1
