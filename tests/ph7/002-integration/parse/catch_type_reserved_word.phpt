--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word in a catch type list is refused, where a qualified one is a name
--FILE--
<?php
foreach ([
    'try {} catch ( finally $e ) {}',
    'try {} catch ( A | finally $e ) {}',
    'try {} catch ( A | fn $e ) {}',
    'try {} catch ( fn A | B $e ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
try {
    throw new LogicException("x");
} catch (\finally | namespace\list | Ns\fn | LogicException $e) {
    echo get_class($e), "\n";
}
--EXPECT--
"try {} catch ( finally $e ) {}": syntax error, unexpected token "finally" @1
"try {} catch ( A | finally $e ) {}": syntax error, unexpected token "finally" @1
"try {} catch ( A | fn $e ) {}": syntax error, unexpected token "fn" @1
"try {} catch ( fn A | B $e ) {}": syntax error, unexpected token "fn" @1
LogicException
