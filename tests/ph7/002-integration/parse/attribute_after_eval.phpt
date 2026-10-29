--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group between eval and its ( is named wanting the (
--FILE--
<?php
foreach ([
    'eval #[A] ( "1;" ) ;',
    '$x = eval #[A] ( "1;" ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"eval #[A] ( \"1;\" ) ;": syntax error, unexpected token "#[", expecting "(" @1
"$x = eval #[A] ( \"1;\" ) ;": syntax error, unexpected token "#[", expecting "(" @1
