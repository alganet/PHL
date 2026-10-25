--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc starts only where `<<<` and its label end the line; elsewhere `<<<` is `<<` and `<`
--FILE--
<?php
foreach ([
    "\$x = <<<EOT  \n  hello\n  EOT;\n",
    "\$x = <<<EOT x\n  hello\n  EOT;\n",
    "echo 1 <<< 2;",
    "\$x = <<<  EOT\n  hi\n  EOT;\necho \$x, \"|\\n\";",
    "\$x = <<<\"Q\"\n  q\n  Q;\n\$y = <<<'N'\n  n\n  N;\necho \$x, \$y, \"|\\n\";",
    "\$x = <<<EOT\r\n  crlf\r\n  EOT;\r\necho \$x, \"|\\n\";",
    "echo 1 << 2, \"\\n\";",
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = <<<EOT  \n  hello\n  EOT;\n": syntax error, unexpected token "<<" @1
"$x = <<<EOT x\n  hello\n  EOT;\n": syntax error, unexpected token "<<" @1
"echo 1 <<< 2;": syntax error, unexpected token "<" @1
hi|
qn|
crlf|
4
