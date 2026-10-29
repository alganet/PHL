--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `&` opening a subscript's index takes no reference: php names it wanting the `]`
--FILE--
<?php
foreach ([
    '$r [ & $a = 0 ] ;',
    '$x = $r [ & $a ] ;',
    '$x = [ 1, & $a ]; echo "literal\n";',
    '$x = [ [ & $a ] ]; echo "nested\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$r [ & $a = 0 ] ;": syntax error, unexpected token "&", expecting "]" @1
"$x = $r [ & $a ] ;": syntax error, unexpected token "&", expecting "]" @1
literal
nested
