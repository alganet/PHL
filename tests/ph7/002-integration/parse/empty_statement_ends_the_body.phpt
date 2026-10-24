--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A semicolon after a statement body is an empty statement of its own: an else or a while after it is stray
--FILE--
<?php
foreach ([
    'if ($x) echo 1; ; else echo 2;',
    'if ($x) { echo 1; } ; else echo 2;',
    'if ($x) echo 1;; elseif (1) echo 2;',
    'do {} ; while (0);',
    'try {} catch (E $e) {} ; finally {}',
    '$x = 0; if ($x) $f = function () {}; else echo "else ";',
    '$x = 0; if ($x) while (0); else echo "else2 ";',
    'if (1) {}; while (0) {}; foreach ([1] as $v) {}; echo "empty-ok\n";',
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
"if ($x) echo 1; ; else echo 2;": syntax error, unexpected token "else", expecting end of file @1
"if ($x) { echo 1; } ; else echo 2;": syntax error, unexpected token "else", expecting end of file @1
"if ($x) echo 1;; elseif (1) echo 2;": syntax error, unexpected token "elseif", expecting end of file @1
"do {} ; while (0);": syntax error, unexpected token ";", expecting "while" @1
"try {} catch (E $e) {} ; finally {}": syntax error, unexpected token "finally", expecting end of file @1
else "$x = 0; if ($x) $f = function () {}; else echo \"else \";": ran
else2 "$x = 0; if ($x) while (0); else echo \"else2 \";": ran
empty-ok
"if (1) {}; while (0) {}; foreach ([1] as $v) {}; echo \"empty-ok\\n\";": ran
