--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a catch header or after finally is named
--FILE--
<?php
foreach ([
    'try { } catch #[A] ( E $e ) { }',
    'try { } catch ( E #[A] $e ) { }',
    'try { } catch ( E | #[A] F $e ) { }',
    'try { } catch ( E $e ) #[A] { }',
    'try { } finally #[A] { }',
    'function g() { try { yield; } finally #[A] { } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"try { } catch #[A] ( E $e ) { }": syntax error, unexpected token "#[", expecting "(" @1
"try { } catch ( E #[A] $e ) { }": syntax error, unexpected token "#[", expecting ")" @1
"try { } catch ( E | #[A] F $e ) { }": syntax error, unexpected token "#[" @1
"try { } catch ( E $e ) #[A] { }": syntax error, unexpected token "#[", expecting "{" @1
"try { } finally #[A] { }": syntax error, unexpected token "#[", expecting "{" @1
"function g() { try { yield; } finally #[A] { } }": syntax error, unexpected token "#[", expecting "{" @1
