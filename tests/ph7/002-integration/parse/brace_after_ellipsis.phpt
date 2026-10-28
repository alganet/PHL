--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A brace after an ellipsis is named before the closer crossing it
--FILE--
<?php
foreach ([
    'strlen ( ... { ) ;',
    'strlen ( ... { } ) ;',
    '$h = Cls :: sm ( ... { ) ;',
    '$o -> m ( ... { ) ;',
    '[ ... { ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo strlen(...)("abc"), "\n";
--EXPECT--
"strlen ( ... { ) ;": syntax error, unexpected token "{" @1
"strlen ( ... { } ) ;": syntax error, unexpected token "{" @1
"$h = Cls :: sm ( ... { ) ;": syntax error, unexpected token "{" @1
"$o -> m ( ... { ) ;": syntax error, unexpected token "{" @1
"[ ... { ] ;": syntax error, unexpected token "{" @1
3
