--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
str_getcsv(): an enclosure opening on the last byte meets the byte past the text
--FILE--
<?php
/* php's enclosure loop looks at the byte after an enclosure that opens on
 * the last byte of the text before it knows the text is over: the line
 * ending's first byte, or the terminating NUL. An escape set to that byte is
 * copied into the still-open field, and the line ending follows it. */
$cases = [
    ['y', ',', 'y', "\0"],
    ["\0yy", 'y', 'y', "\0"],
    ['"', ',', '"', "\0"],
    ["a,\"", ',', '"', "\0"],
    ["\"\n", ',', '"', "\n"],
    ["a,\"\r\n", ',', '"', "\r"],
    ["\"\n", ',', '"', '\\'],
    ["\"\n", ',', "\n", '\\'],
    ['"', ',', "\0", '\\'],
    ['"ab', ',', '"', "\0"],
];
foreach ($cases as $args) {
    echo json_encode($args), " => ", json_encode(str_getcsv(...$args)), "\n";
}
--EXPECT--
["y",",","y","\u0000"] => ["\u0000"]
["\u0000yy","y","y","\u0000"] => ["\u0000","\u0000"]
["\"",",","\"","\u0000"] => ["\u0000"]
["a,\"",",","\"","\u0000"] => ["a","\u0000"]
["\"\n",",","\"","\n"] => ["\n\n"]
["a,\"\r\n",",","\"","\r"] => ["a","\r\r\n"]
["\"\n",",","\"","\\"] => ["\n"]
["\"\n",",","\n","\\"] => ["\""]
["\"",",","\u0000","\\"] => ["\""]
["\"ab",",","\"","\u0000"] => ["ab"]
