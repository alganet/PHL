--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group between function and a method's name is named
--FILE--
<?php
foreach ([
    'class A { function #[A] f ( ) { } }',
    'class A { function & #[A] f ( ) { } }',
    'interface I { public function #[A] f ( ) : void ; }',
    'trait T { abstract function #[A] g ( ) ; }',
    'enum E { public function #[A] f ( ) { } }',
    '$o = new class { public function #[A] __construct ( ) { } } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A { function #[A] f ( ) { } }": syntax error, unexpected token "#[" @1
"class A { function & #[A] f ( ) { } }": syntax error, unexpected token "#[" @1
"interface I { public function #[A] f ( ) : void ; }": syntax error, unexpected token "#[" @1
"trait T { abstract function #[A] g ( ) ; }": syntax error, unexpected token "#[" @1
"enum E { public function #[A] f ( ) { } }": syntax error, unexpected token "#[" @1
"$o = new class { public function #[A] __construct ( ) { } } ;": syntax error, unexpected token "#[" @1
