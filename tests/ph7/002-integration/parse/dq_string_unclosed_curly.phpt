--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A double-quoted string whose {$ never closes names the token php's scanner reads after the variable
--FILE--
<?php
foreach ([
    '$x = "a {$b";',
    '$x = "a {$b[1";',
    '$x = "a {$b->c";',
    "\$x = \"a {\$b\n\";\n\$y = 2;",
    '$x = "a {$b" . "c";',
    '$x = "a {$b" . "c $d";',
    '$x = "a {$b c";',
    '$x = "a {$b 12";',
    '$b = "v"; echo "a {$b}", "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = \"a {$b\";": syntax error, unexpected double-quote mark, expecting "->" or "?->" or "[" @1
"$x = \"a {$b[1\";": syntax error, unexpected double-quote mark, expecting "]" @1
"$x = \"a {$b->c\";": syntax error, unexpected double-quote mark, expecting "->" or "?->" or "[" @1
"$x = \"a {$b\n\";\n$y = 2;": syntax error, unexpected double-quote mark, expecting "->" or "?->" or "[" @2
"$x = \"a {$b\" . \"c\";": syntax error, unexpected double-quoted string " . ", expecting "->" or "?->" or "[" @1
"$x = \"a {$b\" . \"c $d\";": syntax error, unexpected double-quoted string " . ", expecting "->" or "?->" or "[" @1
"$x = \"a {$b c\";": syntax error, unexpected identifier "c", expecting "->" or "?->" or "[" @1
"$x = \"a {$b 12\";": syntax error, unexpected integer "12", expecting "->" or "?->" or "[" @1
a v
