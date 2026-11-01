--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc whose lines end in a lone carriage return
--FILE--
<?php
$x = 'X';
$cases = [
    "return <<<EOT\rone\r\rtwo $x\rEOT;",
    "return <<<'EOT'\r  one\r  two\r  EOT;",
    "return <<<EOT\r\tone\r\r\t{\$x}\r\tEOT;",
    "return <<<EOT\r\n  one\r\n  two\r\n  EOT;",
];
foreach ($cases as $code) {
    var_dump(addcslashes(eval($code), "\r\n\t"));
}
--EXPECT--
string(12) "one\r\rtwo X"
string(8) "one\rtwo"
string(8) "one\r\rX"
string(10) "one\r\ntwo"
