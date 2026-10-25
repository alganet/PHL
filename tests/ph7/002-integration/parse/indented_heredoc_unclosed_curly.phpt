--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An indented heredoc whose interpolation never closes names its closing label, on the label's line
--FILE--
<?php
foreach ([
    "\$x = <<<EOT\n  hello {\$name\n  EOT;\n",
    "\$x = <<<EOT\n    a\n      b {\$o->p[1\n    EOT;\n",
    "\$x = <<<EOT\n\thello {\$name\n\tEOT;\n",
    "\$x = <<<EOT\nhello {\$name\nEOT;\n",
    "\$name = 'n'; echo <<<EOT\n  hello {\$name}\n  EOT;\n",
] as $src) {
    try {
        eval($src);
        echo "\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = <<<EOT\n  hello {$name\n  EOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\n    a\n      b {$o->p[1\n    EOT;\n": syntax error, unexpected identifier "EOT", expecting "]" @4
"$x = <<<EOT\n\thello {$name\n\tEOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
"$x = <<<EOT\nhello {$name\nEOT;\n": syntax error, unexpected identifier "EOT", expecting "->" or "?->" or "[" @3
hello n
