--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait use's adaptation block and trait list are judged by php's grammar, named at the first refused token
--FILE--
<?php
trait TaU { function m() {} function n() {} }
foreach ([
    'class TaA { use TaU { m protected n; } }',
    'class TaB { use TaU { m insteadof; } }',
    'class TaC { use TaU { m as z n; } }',
    'class TaD { use TaU { m as protected n } }',
    'class TaE { use TaU { TaU::m protected; } }',
    'class TaF { use TaU { TaU::m insteadof A B; } }',
    'class TaG { use TaU { m as 1; } }',
    'class TaH { use TaU { m; } }',
    'class TaI { use TaU { TaU:: as x; } }',
    'class TaJ { use TaMissing { m protected n; } }',
    'class TaK { use ; }',
    'class TaL { use TaU, ; }',
    'class TaM { use TaU { m as public static; n as protected list; } }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"class TaA { use TaU { m protected n; } }": syntax error, unexpected token "protected", expecting "::" @1
"class TaB { use TaU { m insteadof; } }": syntax error, unexpected token "insteadof", expecting "::" @1
"class TaC { use TaU { m as z n; } }": syntax error, unexpected identifier "n", expecting ";" @1
"class TaD { use TaU { m as protected n } }": syntax error, unexpected token "}", expecting ";" @1
"class TaE { use TaU { TaU::m protected; } }": syntax error, unexpected token "protected", expecting "as" @1
"class TaF { use TaU { TaU::m insteadof A B; } }": syntax error, unexpected identifier "B", expecting ";" @1
"class TaG { use TaU { m as 1; } }": syntax error, unexpected integer "1" @1
"class TaH { use TaU { m; } }": syntax error, unexpected token ";", expecting "::" @1
"class TaI { use TaU { TaU:: as x; } }": syntax error, unexpected identifier "x", expecting "as" @1
"class TaJ { use TaMissing { m protected n; } }": syntax error, unexpected token "protected", expecting "::" @1
"class TaK { use ; }": syntax error, unexpected token ";" @1
"class TaL { use TaU, ; }": syntax error, unexpected token ";" @1
"class TaM { use TaU { m as public static; n as protected list; } }": ran
