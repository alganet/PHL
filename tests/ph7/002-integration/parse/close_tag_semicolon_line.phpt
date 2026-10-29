--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The `;` a `?>` stands for is reported on the line the tag sits on, blank lines before it included
--FILE--
<?php
foreach ([
    "class\n\n ?>x<?php A { }",
    "\$a = 1 +\n ?>x<?php 2;",
    "echo\n\t\n ?>x",
    "\$a = [1,\n ?>x<?php 2];",
    "f(1,\n ?>x",
    "if (\n\n ?><?php 1) { }",
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"class\n\n ?>x<?php A { }": syntax error, unexpected token ";", expecting identifier @3
"$a = 1 +\n ?>x<?php 2;": syntax error, unexpected token ";" @2
"echo\n\t\n ?>x": syntax error, unexpected token ";" @3
"$a = [1,\n ?>x<?php 2];": syntax error, unexpected token ";", expecting "]" @2
"f(1,\n ?>x": syntax error, unexpected token ";", expecting ")" @2
"if (\n\n ?><?php 1) { }": syntax error, unexpected token ";" @3
