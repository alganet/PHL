--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in an anonymous class's header is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    '$o = new class implements Countable #[A] { function count(): int { return 0; } };',
    '$o = new class #[A] { };',
    '$o = new class ( 1 ) #[A] { };',
    '$o = new class #[A] ( 1 ) { };',
    '$o = new class extends #[A] ArrayObject { };',
    '$o = new #[A] class { }; echo get_class($o) === "" ? "" : "anonymous\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o = new class implements Countable #[A] { function count(): int { return 0; } };": syntax error, unexpected token "#[", expecting "{" @1
"$o = new class #[A] { };": syntax error, unexpected token "#[", expecting "{" @1
"$o = new class ( 1 ) #[A] { };": syntax error, unexpected token "#[", expecting "{" @1
"$o = new class #[A] ( 1 ) { };": syntax error, unexpected token "#[", expecting "{" @1
"$o = new class extends #[A] ArrayObject { };": syntax error, unexpected token "#[" @1
anonymous
