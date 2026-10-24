--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class declaration with no name is php's parse error at the token where the name belongs
--FILE--
<?php
foreach ([
    'readonly class { }',
    'final class { }',
    'abstract class { }',
    'final readonly class { }',
    'abstract class $x {}',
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
"readonly class { }": syntax error, unexpected token "{", expecting identifier @1
"final class { }": syntax error, unexpected token "{", expecting identifier @1
"abstract class { }": syntax error, unexpected token "{", expecting identifier @1
"final readonly class { }": syntax error, unexpected token "{", expecting identifier @1
"abstract class $x {}": syntax error, unexpected variable "$x", expecting identifier @1
