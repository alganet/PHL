--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A cast or prefix operator with no operand names the right token, and a cast is named by its canonical spelling
--DESCRIPTION--
`f(int)` is the name `f` followed by the `(int)` cast token, which cannot
follow a finished term: php names the cast, with the enclosing construct's
closer, however it was spelled (`( INT )` is "(int)"). A prefix operator that
starts an operand but has none (`$x = (int);`, `f((int))`) names the token
after it. Here both named the statement's end.
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-prefix-noop-' . getmypid();
@mkdir($dir);

$cases = [
    'f(int);',
    'f(  INT  );',
    '$o->m(bool);',
    'g()(unset);',
    '$a (array);',
    '$a (array) $b;',
    'echo f(string), 1;',
    'return f(float);',
    '$a !;',
    'echo 1 ~;',
    '$x = (int);',
    'f((int));',
    'f(1, (object));',
    '[(int)];',
    '$x = 1 + !;',
    '$x = (int) (string);',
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
f(int);               unexpected token "(int)"
f(  INT  );           unexpected token "(int)"
$o->m(bool);          unexpected token "(bool)"
g()(unset);           unexpected token "(unset)"
$a (array);           unexpected token "(array)"
$a (array) $b;        unexpected token "(array)"
echo f(string), 1;    unexpected token "(string)", expecting "," or ";"
return f(float);      unexpected token "(float)", expecting ";"
$a !;                 unexpected token "!"
echo 1 ~;             unexpected token "~", expecting "," or ";"
$x = (int);           unexpected token ";"
f((int));             unexpected token ")"
f(1, (object));       unexpected token ")"
[(int)];              unexpected token "]"
$x = 1 + !;           unexpected token ";"
$x = (int) (string);  unexpected token ";"
