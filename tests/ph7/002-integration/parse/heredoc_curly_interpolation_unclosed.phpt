--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc's `{$...` that never closes is php's parse error at the closing label
--FILE--
<?php
$a = [1, 2]; $name = "n"; $o = new stdClass; $o->p = "q"; $f = "strlen";
foreach ([
    "\$x = <<<EOT\n  hello {\$name\nEOT;\n",
    "\$x = <<<EOT\nx {\$o->p\nEOT;\n",
    "\$x = <<<EOT\ny {\$a[1\nEOT;\n",
    "\$x = <<<EOT\nz {\$a + 1\nEOT;\n",
    "\$x = <<<EOT\nw {\$f(\"x\")\nEOT;\n",
    "\$x = <<<EOT\nu {\$f(\"x\"\nEOT;\n",
    "\$x = <<<EOT\nok {\$a[0]} {\$o->p} done\nEOT;\necho \$x, \"\\n\";\n",
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = <<<EOT\n  hello {$name\nEOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\nx {$o->p\nEOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\ny {$a[1\nEOT;\n": syntax error, unexpected identifier "EOT", expecting "]" @3
"$x = <<<EOT\nz {$a + 1\nEOT;\n": syntax error, unexpected token "+", expecting "->" or "?->" or "[" @2
"$x = <<<EOT\nw {$f(\"x\")\nEOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\nu {$f(\"x\"\nEOT;\n": syntax error, unexpected identifier "EOT", expecting ")" @3
ok 1 q done
