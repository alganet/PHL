--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A namespace header's compile fatal loses to a syntax error in the block after it
--FILE--
<?php
foreach ([
    'namespace N { namespace { class f ( ) ; }',
    'namespace N { namespace M { class f ( ) ; } }',
    'echo 1; namespace N { class f ( ) ; }',
    'namespace N; namespace M { class f ( ) ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"namespace N { namespace { class f ( ) ; }": syntax error, unexpected token "(", expecting "{" @1
"namespace N { namespace M { class f ( ) ; } }": syntax error, unexpected token "(", expecting "{" @1
"echo 1; namespace N { class f ( ) ; }": syntax error, unexpected token "(", expecting "{" @1
"namespace N; namespace M { class f ( ) ; }": syntax error, unexpected token "(", expecting "{" @1
