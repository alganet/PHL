--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An indented heredoc dedents only its literal lines: a line inside an open interpolation is code
--FILE--
<?php
$name = "N"; $a = ["k" => "v"];
$x = <<<EOT
  hello {$name
}
  x {$a[
"k"
]} y
    deeper
  EOT;
var_dump($x);
try {
    eval("\$y = <<<EOT\n  a {\$a[\n\"k\"]}\n b\n  EOT;\n");
} catch (ParseError $e) {
    echo $e->getMessage(), " @", $e->getLine(), "\n";
}
--EXPECT--
string(22) "hello N
x v y
  deeper"
Invalid body indentation level (expecting an indentation level of at least 2) @4
