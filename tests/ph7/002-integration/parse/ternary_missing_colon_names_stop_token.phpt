--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ternary missing its colon or else expression names the token php stops on
--DESCRIPTION--
With no `:`, php's parse error names the first token its then expression
cannot take: a stray term inside it, or, when the expression is complete, the
token past it -- the statement's `;`, a group's `)`, an argument's `,`, an
array's `]`. A `:` with nothing after it is a parse error on the token past
the `:` (not a fatal of its own), and a `?` at the end of the file is
"unexpected end of file".
--FILE--
<?php
foreach ([
    'echo $x ? 1 2;',
    '$a = $x ? f() g();',
    '$a = $x ? [1] "s";',
    '$a = $x ? $y ? 1 : 2 3;',
    '$a = ($x ? 1);',
    'f($x ? 1, 2);',
    '$a = [$x ? 1];',
    'if ($x ? 1) {}',
    '$a = $x ? 1;',
    '$a = $x ? 1 : ;',
    '$a = $x ?: ;',
    '$a = f($x ?: );',
    '$a = [$x ? 1 : ];',
    '$a = $x ?',
] as $code) {
    $f = tempnam(sys_get_temp_dir(), 'ter');
    file_put_contents($f, "<?php\n" . $code . "\n");
    $out = (string)shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    unlink($f);
    echo str_pad($code, 26), ' => ', trim(str_replace([$f, strtr($f, '/', '\\')], 'F', strtok($out, "\n"))), "\n";
}
--EXPECT--
echo $x ? 1 2;             => Parse error: syntax error, unexpected integer "2" in F on line 2
$a = $x ? f() g();         => Parse error: syntax error, unexpected identifier "g" in F on line 2
$a = $x ? [1] "s";         => Parse error: syntax error, unexpected double-quoted string "s" in F on line 2
$a = $x ? $y ? 1 : 2 3;    => Parse error: syntax error, unexpected integer "3" in F on line 2
$a = ($x ? 1);             => Parse error: syntax error, unexpected token ")" in F on line 2
f($x ? 1, 2);              => Parse error: syntax error, unexpected token "," in F on line 2
$a = [$x ? 1];             => Parse error: syntax error, unexpected token "]" in F on line 2
if ($x ? 1) {}             => Parse error: syntax error, unexpected token ")" in F on line 2
$a = $x ? 1;               => Parse error: syntax error, unexpected token ";" in F on line 2
$a = $x ? 1 : ;            => Parse error: syntax error, unexpected token ";" in F on line 2
$a = $x ?: ;               => Parse error: syntax error, unexpected token ";" in F on line 2
$a = f($x ?: );            => Parse error: syntax error, unexpected token ")" in F on line 2
$a = [$x ? 1 : ];          => Parse error: syntax error, unexpected token "]" in F on line 2
$a = $x ?                  => Parse error: syntax error, unexpected end of file in F on line 3
