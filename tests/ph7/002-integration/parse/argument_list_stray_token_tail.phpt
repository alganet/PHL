--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray => or statement end after a call argument expects the argument list's closing parenthesis
--DESCRIPTION--
Once php has read an argument -- or an argument and its comma -- a token
that cannot continue the list is a parse error expecting ")": `f(1 => 2)`,
`f(1, => 2)`, `f(1, ;`. Right after the `(`, a named argument's `:`, a
`...` or an operator it still wants an expression and names no tail.
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-arg-tail-' . getmypid();
@mkdir($dir);

$cases = [
    'f(1 => 2);',
    'f(1, => 2);',
    'f($a[0] => 1);',
    'f(g() => 1);',
    '$o->m(1, 2 => 3);',
    'new C(1, => 2);',
    'C::m("s" => 1);',
    'if (f(true => 1)) {}',
    'f(1, ;',
    'f(1;',
    'echo f(g(1);',
    'f(=> 2);',
    'f(a: => 1);',
    'f(...=> 1);',
    'f(1 + => 2);',
    'f(;',
    'f(1 +;',
    '(1;',
    'echo (1 => 2);',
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
        $verdict = $m[1];
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo str_pad($src, 22), $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
f(1 => 2);            unexpected token "=>", expecting ")"
f(1, => 2);           unexpected token "=>", expecting ")"
f($a[0] => 1);        unexpected token "=>", expecting ")"
f(g() => 1);          unexpected token "=>", expecting ")"
$o->m(1, 2 => 3);     unexpected token "=>", expecting ")"
new C(1, => 2);       unexpected token "=>", expecting ")"
C::m("s" => 1);       unexpected token "=>", expecting ")"
if (f(true => 1)) {}  unexpected token "=>", expecting ")"
f(1, ;                unexpected token ";", expecting ")"
f(1;                  unexpected token ";", expecting ")"
echo f(g(1);          unexpected token ";", expecting ")"
f(=> 2);              unexpected token "=>"
f(a: => 1);           unexpected token "=>"
f(...=> 1);           unexpected token "=>"
f(1 + => 2);          unexpected token "=>"
f(;                   unexpected token ";"
f(1 +;                unexpected token ";"
(1;                   unexpected token ";"
echo (1 => 2);        unexpected token "=>"
