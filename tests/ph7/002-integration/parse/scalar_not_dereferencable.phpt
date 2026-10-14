--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A number, a heredoc, a magic constant or a closure literal followed by an operator php cannot apply to it is a parse error naming that operator
--DESCRIPTION--
php's grammar dereferences a variable, a parenthesised expression, a quoted
string, an array literal, a constant and `new`. A number, a heredoc and a
nowdoc are scalars it does not dereference at all: `(`, `[`, `->`, `?->` and
`::` after one are a parse error at the operator. A magic constant is a
constant, so `[` and `->` are runtime questions, but it is no name: it can be
neither called nor used as a class before `::`. A closure literal is no
dereferencable either. The error's "expecting" tail is the enclosing
construct's closer. Here `echo 1();` printed 1 (the parenthesis read as an
empty group), `__LINE__()` and `<<<X` subscripts ran, and the others were
refused at run time or with a sentence of php's own.
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-scalar-deref-' . getmypid();
@mkdir($dir);

$cases = [
    'echo 1();',
    'echo 1.5(2);',
    'echo 0x1 ();',
    '$x = 1();',
    'return 1();',
    'f(1(), 2);',
    '$a[1()];',
    'echo [1 => 1()];',
    'echo array(1());',
    'for (;;1()) {}',
    'echo 1(...);',
    'echo 1()[0];',
    'echo 1[0];',
    '1[0] = 2;',
    'echo 1->x;',
    'echo 1?->x;',
    'echo 1::x;',
    'echo 1::class;',
    'echo __LINE__();',
    'echo __class__();',
    'echo __DIR__::x;',
    'echo __LINE__[0];',
    'echo __LINE__->x;',
    "echo <<<X\na\nX();",
    "echo <<<'X'\na\nX[0];",
    "echo <<<X\na\nX->p;",
    'echo function () {}();',
    'f(function () {}());',
    '$a[function () {}()];',
    'echo fn () => 1();',
    'echo (1)();',
    'echo "s"();',
    'echo PHP_EOL();',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/syntax error, (.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo str_replace("\n", '\n', $src), "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
echo 1();
    unexpected token "(", expecting "," or ";" (line 2)
echo 1.5(2);
    unexpected token "(", expecting "," or ";" (line 2)
echo 0x1 ();
    unexpected token "(", expecting "," or ";" (line 2)
$x = 1();
    unexpected token "(" (line 2)
return 1();
    unexpected token "(", expecting ";" (line 2)
f(1(), 2);
    unexpected token "(", expecting ")" (line 2)
$a[1()];
    unexpected token "(", expecting "]" (line 2)
echo [1 => 1()];
    unexpected token "(", expecting "]" (line 2)
echo array(1());
    unexpected token "(", expecting ")" (line 2)
for (;;1()) {}
    unexpected token "(", expecting ")" (line 2)
echo 1(...);
    unexpected token "(", expecting "," or ";" (line 2)
echo 1()[0];
    unexpected token "(", expecting "," or ";" (line 2)
echo 1[0];
    unexpected token "[", expecting "," or ";" (line 2)
1[0] = 2;
    unexpected token "[" (line 2)
echo 1->x;
    unexpected token "->", expecting "," or ";" (line 2)
echo 1?->x;
    unexpected token "?->", expecting "," or ";" (line 2)
echo 1::x;
    unexpected token "::", expecting "," or ";" (line 2)
echo 1::class;
    unexpected token "::", expecting "," or ";" (line 2)
echo __LINE__();
    unexpected token "(", expecting "," or ";" (line 2)
echo __class__();
    unexpected token "(", expecting "," or ";" (line 2)
echo __DIR__::x;
    unexpected token "::", expecting "," or ";" (line 2)
echo __LINE__[0];
    accepted
echo __LINE__->x;
    accepted
echo <<<X\na\nX();
    unexpected token "(", expecting "," or ";" (line 4)
echo <<<'X'\na\nX[0];
    unexpected token "[", expecting "," or ";" (line 4)
echo <<<X\na\nX->p;
    unexpected token "->", expecting "," or ";" (line 4)
echo function () {}();
    unexpected token "(", expecting "," or ";" (line 2)
f(function () {}());
    unexpected token "(", expecting ")" (line 2)
$a[function () {}()];
    unexpected token "(", expecting "]" (line 2)
echo fn () => 1();
    unexpected token "(", expecting "," or ";" (line 2)
echo (1)();
    accepted
echo "s"();
    accepted
echo PHP_EOL();
    accepted
