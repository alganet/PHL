--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A strict_types declare in block mode loses to a syntax error in its body
--FILE--
<?php
foreach ([
    'declare(strict_types=1) "a" $s = ;',
    'declare(strict_types=1) { 1 2; }',
    'declare(strict_types=1) echo 1 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"declare(strict_types=1) \"a\" $s = ;": syntax error, unexpected variable "$s" @1
"declare(strict_types=1) { 1 2; }": syntax error, unexpected integer "2" @1
"declare(strict_types=1) echo 1 2;": syntax error, unexpected integer "2", expecting "," or ";" @1
