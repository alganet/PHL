--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A namespace name is segments joined by backslashes: a second name after the first is php's parse error
--FILE--
<?php
foreach ([
    'namespace namespace N;',
    'namespace NsA NsB;',
    'namespace NsA\NsB NsC;',
    'namespace NsA\namespace\NsB; echo __NAMESPACE__, "\n";',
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
"namespace namespace N;": syntax error, unexpected identifier "N", expecting "{" @1
"namespace NsA NsB;": syntax error, unexpected identifier "NsB", expecting "{" @1
"namespace NsA\\NsB NsC;": syntax error, unexpected identifier "NsC", expecting "{" @1
NsA\namespace\NsB
"namespace NsA\\namespace\\NsB; echo __NAMESPACE__, \"\\n\";": ran
