--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc's {${name} or {$$name left open wants the chain to go on at the closing label
--FILE--
<?php
foreach ([
    "\$x = <<<EOT\n  hello {\${name}\n  EOT;\n",
    "\$x = <<<EOT\n  hello {\$\$name\n  EOT;\n",
    "\$x = <<<EOT\n  hello {\${name}->x\n  EOT;\n",
    "\$x = <<<EOT\n  hello {\$name\n  EOT;\n",
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = <<<EOT\n  hello {${name}\n  EOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\n  hello {$$name\n  EOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\n  hello {${name}->x\n  EOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\n  hello {$name\n  EOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
