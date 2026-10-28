--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A qualified name apart from the scope word before it in a catch type is a second name, named
--FILE--
<?php
foreach ([
    'try {} catch ( static \A\B $e ) { }',
    'try {} catch ( self \A $e ) { }',
    'try {} catch ( A \B $e ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
try { throw new \LogicException("x"); } catch ( \RuntimeException | \LogicException $e ) { echo get_class($e), "\n"; }
--EXPECT--
"try {} catch ( static \\A\\B $e ) { }": syntax error, unexpected fully qualified name "\A\B", expecting ")" @1
"try {} catch ( self \\A $e ) { }": syntax error, unexpected fully qualified name "\A", expecting ")" @1
"try {} catch ( A \\B $e ) { }": syntax error, unexpected fully qualified name "\B", expecting ")" @1
LogicException
