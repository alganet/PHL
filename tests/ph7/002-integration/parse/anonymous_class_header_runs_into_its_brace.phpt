--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class's header is refused where it does not run into its body's `{`
--FILE--
<?php
foreach ([
    'new class ( int ) extends P {};',
    'new class(array) {};',
    'new class 1 {};',
    'new class foo {};',
    'new class $x {};',
    'new class (1) foo {};',
    'new class extends (int) {};',
    'new class extends {};',
    'new class implements I, {};',
    'new class extends P (1) {};',
    'new class ;',
    'new class (1) ;',
    'new class::x;',
    'new readonly class 1 {};',
    'new class',
    '$o = new class(...[1]) { function __construct(public $v) {} }; echo $o->v, "\n";',
    'echo stdClass::class, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"new class ( int ) extends P {};": syntax error, unexpected token "(int)", expecting "{" @1
"new class(array) {};": syntax error, unexpected token "(array)", expecting "{" @1
"new class 1 {};": syntax error, unexpected integer "1", expecting "{" @1
"new class foo {};": syntax error, unexpected identifier "foo", expecting "{" @1
"new class $x {};": syntax error, unexpected variable "$x", expecting "{" @1
"new class (1) foo {};": syntax error, unexpected identifier "foo", expecting "{" @1
"new class extends (int) {};": syntax error, unexpected token "(int)" @1
"new class extends {};": syntax error, unexpected token "{" @1
"new class implements I, {};": syntax error, unexpected token "{" @1
"new class extends P (1) {};": syntax error, unexpected token "(", expecting "{" @1
"new class ;": syntax error, unexpected token ";", expecting "{" @1
"new class (1) ;": syntax error, unexpected token ";", expecting "{" @1
"new class::x;": syntax error, unexpected token "::", expecting "{" @1
"new readonly class 1 {};": syntax error, unexpected integer "1", expecting "{" @1
"new class": syntax error, unexpected end of file, expecting "{" @1
1
stdClass
