--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
"{$}" is the parse error naming the closing brace, not the end of the file
--DESCRIPTION--
In `"{$}"` (or `"{$$}"`) the `$` run reaches the closing `}` with no name, and
php's parser names that brace: syntax error, unexpected token "}", expecting
variable or "{" or "$", on its line. This engine compiled the run from a token
stream that ends before the brace, so it reported "unexpected end of file" on
the line after the script.
--FILE--
<?php
/* A `{$` interpolation whose `$` run reaches the closing `}` with no name is php's
 * parse error naming that `}`, on its line -- not the end of the file. */
foreach (['"{$}"', '"a{$ }b"', '"{$$}"', "\"x\n{\$}\"", "<<<E\n{\$}\nE"] as $str) {
    try {
        eval("echo $str;");
    } catch (ParseError $e) {
        echo $e->getMessage(), " (line ", $e->getLine(), ")\n";
    }
}
$a = 'q';
$q = 3;
echo "{$$a}\n";
?>
--EXPECT--
syntax error, unexpected token "}", expecting variable or "{" or "$" (line 1)
syntax error, unexpected token "}", expecting variable or "{" or "$" (line 1)
syntax error, unexpected token "}", expecting variable or "{" or "$" (line 1)
syntax error, unexpected token "}", expecting variable or "{" or "$" (line 2)
syntax error, unexpected token "}", expecting variable or "{" or "$" (line 2)
3
