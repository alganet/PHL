--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc the input ends inside loses to an error before it
--FILE--
<?php
foreach ([
    '$h = <<<NOW
 raw
  NOW;
$i = <<<EOT
abc',
    'h = <<<NOW
  raw
  NOW;
$i = <<<"EO"
  {$x}
  EOT;',
    '$x = ; $h = <<<EOT
abc',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$h = <<<NOW\n raw\n  NOW;\n$i = <<<EOT\nabc": Invalid body indentation level (expecting an indentation level of at least 2) @2
"h = <<<NOW\n  raw\n  NOW;\n$i = <<<\"EO\"\n  {$x}\n  EOT;": syntax error, unexpected token "=" @1
"$x = ; $h = <<<EOT\nabc": syntax error, unexpected token ";" @1
