--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before a try's catch or finally ends the try, and the clause is named
--FILE--
<?php
foreach ([
    'try { } #[A] catch ( E $e ) { }',
    'try { } #[A] finally { }',
    'try { } catch ( E $e ) { } #[A] finally { }',
    'try { } catch ( E $e ) { } #[A] catch ( F $f ) { }',
    'function g() { try { yield; } catch ( E $e ) { } #[A] finally { } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"try { } #[A] catch ( E $e ) { }": syntax error, unexpected token "catch" @1
"try { } #[A] finally { }": syntax error, unexpected token "finally" @1
"try { } catch ( E $e ) { } #[A] finally { }": syntax error, unexpected token "finally" @1
"try { } catch ( E $e ) { } #[A] catch ( F $f ) { }": syntax error, unexpected token "catch" @1
"function g() { try { yield; } catch ( E $e ) { } #[A] finally { } }": syntax error, unexpected token "finally" @1
