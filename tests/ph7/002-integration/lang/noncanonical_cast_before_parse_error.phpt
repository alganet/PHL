--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A non-canonical cast past a parse error is never announced
--DESCRIPTION--
php's scanner announces (integer), (boolean), (double) and (binary) as it meets
them, and its parser stops at the first syntax error, so only the casts ahead of
that error are deprecated. This engine announced every cast in the chunk up front,
and printed warnings its own recovery found past the error. The deprecations are
collected by a handler, which both engines call whatever error_reporting says.
--FILE--
<?php
/* The alias-cast sentence is the SCANNER's, and php's parser stops at the first
 * syntax error: a cast ahead of it is announced, one past it never is. A compile
 * fatal comes after the whole file parsed, so every cast goes out ahead of it. And
 * nothing the compiler would say past the first refusal reaches the screen. */
set_error_handler(function ($no, $msg, $file, $line) {
    echo "  [$no] $msg (line $line)\n";
    return true;
});
$cases = [
    'past the error'      => '$x = ; echo (integer) 1;',
    'ahead of the error'  => 'echo (integer) 1; $x = ;',
    'either side'         => "echo (integer) 1;\n\$x = ;\necho (boolean) 1;",
    'same statement'      => 'echo (integer) 1, ; echo (boolean) 1;',
    'ahead of (real)'     => "\$x = (integer) 1;\n(real) 2;",
    'past (real)'         => "(real) 2;\n\$x = (integer) 1;",
    'warning past error'  => "echo 1;\n\$x = ;\necho \"\\400\";\necho (binary) 1;",
    'no error'            => "\$a = (double) 1;\n\$b = (binary) 2;\necho \$a, \$b, \"\\n\";",
];
foreach ($cases as $name => $code) {
    echo "$name:\n";
    try {
        eval($code);
    } catch (ParseError $e) {
        echo "  ParseError: ", $e->getMessage(), " (line ", $e->getLine(), ")\n";
    }
}
echo "done\n";
?>
--EXPECT--
past the error:
  ParseError: syntax error, unexpected token ";" (line 1)
ahead of the error:
  [8192] Non-canonical cast (integer) is deprecated, use the (int) cast instead (line 1)
  ParseError: syntax error, unexpected token ";" (line 1)
either side:
  [8192] Non-canonical cast (integer) is deprecated, use the (int) cast instead (line 1)
  ParseError: syntax error, unexpected token ";" (line 2)
same statement:
  [8192] Non-canonical cast (integer) is deprecated, use the (int) cast instead (line 1)
  ParseError: syntax error, unexpected token ";" (line 1)
ahead of (real):
  [8192] Non-canonical cast (integer) is deprecated, use the (int) cast instead (line 1)
  ParseError: The (real) cast has been removed, use (float) instead (line 2)
past (real):
  ParseError: The (real) cast has been removed, use (float) instead (line 1)
warning past error:
  ParseError: syntax error, unexpected token ";" (line 2)
no error:
  [8192] Non-canonical cast (double) is deprecated, use the (float) cast instead (line 1)
  [8192] Non-canonical cast (binary) is deprecated, use the (string) cast instead (line 2)
12
done
