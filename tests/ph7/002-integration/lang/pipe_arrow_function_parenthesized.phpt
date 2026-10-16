--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function on the right of |> must be parenthesized
--DESCRIPTION--
Unparenthesized, the arrow function's body would swallow every later pipe
of the chain, so php 8.5 refuses it at compile time -- static, by-reference
and attributed forms alike -- naming the line where the pipe chain starts.
A parenthesized one is an ordinary callable.
--FILE--
<?php
echo 3 |> (fn($x) => $x + 1) |> (static fn($x) => $x * 2), "\n";
foreach ([
    "\$r = 1 |> fn(\$x) => \$x;",
    "\$r = 1 |> static fn(\$x) => \$x;",
    "\$r = 1 |> fn&(\$x) => \$x;",
    "\$r = 1 |> fn(\$x) => \$x |> fn(\$y) => \$y;",
    "echo 1;\n\$r = 1\n  |> strval(...)\n  |> fn(\$x) => \$x;",
    "echo 1;\n\$r = [1] |> #[A]\n fn(\$x) => \$x;",
] as $code) {
    $f = tempnam(sys_get_temp_dir(), 'pip');
    file_put_contents($f, "<?php\n" . $code . "\necho 'NEVER';\n");
    $out = (string)shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    unlink($f);
    echo trim(str_replace([$f, strtr($f, '/', '\\')], 'F', strtok($out, "\n"))), "\n";
}
--EXPECT--
8
Fatal error: Arrow functions on the right hand side of |> must be parenthesized in F on line 2
Fatal error: Arrow functions on the right hand side of |> must be parenthesized in F on line 2
Fatal error: Arrow functions on the right hand side of |> must be parenthesized in F on line 2
Fatal error: Arrow functions on the right hand side of |> must be parenthesized in F on line 2
Fatal error: Arrow functions on the right hand side of |> must be parenthesized in F on line 3
Fatal error: Arrow functions on the right hand side of |> must be parenthesized in F on line 3
