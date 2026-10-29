--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a trait use's adaptation block is named
--FILE--
<?php
foreach ([
    'class B { use T { #[A] f as protected g ; } }',
    'class B { use T { f #[A] as protected g ; } }',
    'class B { use T { f as #[A] protected g ; } }',
    'class B { use T { f as protected #[A] g ; } }',
    'class B { use T { f as protected g #[A] ; } }',
    'class B { use T { T #[A] :: h insteadof U ; } }',
    'class B { use T { T :: h #[A] insteadof U ; } }',
    'class B { use T { T :: h insteadof U #[A] ; } }',
    'class B { use T { T :: h insteadof U ; #[A] } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class B { use T { #[A] f as protected g ; } }": syntax error, unexpected token "#[" @1
"class B { use T { f #[A] as protected g ; } }": syntax error, unexpected token "#[", expecting "::" @1
"class B { use T { f as #[A] protected g ; } }": syntax error, unexpected token "#[" @1
"class B { use T { f as protected #[A] g ; } }": syntax error, unexpected token "#[", expecting ";" @1
"class B { use T { f as protected g #[A] ; } }": syntax error, unexpected token "#[", expecting ";" @1
"class B { use T { T #[A] :: h insteadof U ; } }": syntax error, unexpected token "#[", expecting "::" @1
"class B { use T { T :: h #[A] insteadof U ; } }": syntax error, unexpected token "#[", expecting "as" @1
"class B { use T { T :: h insteadof U #[A] ; } }": syntax error, unexpected token "#[", expecting ";" @1
"class B { use T { T :: h insteadof U ; #[A] } }": syntax error, unexpected token "#[" @1
