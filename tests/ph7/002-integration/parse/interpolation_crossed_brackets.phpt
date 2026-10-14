--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A crossed bracket inside a {$...} interpolation is the scanner's "Unclosed ... does not match"
--DESCRIPTION--
php's scanner keeps one bracket stack across a `{$ ... }` interpolation, with
the `{` at its base: a closer that crosses an open bracket, or the `}` that
ends the interpolation while one is still open, is "Unclosed 'X' does not
match 'Y'". Here the expression was tokenized on its own, so the crossing
read as "Unmatched ')'" or as the end of the file.
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$b = [1, 2];
echo "{$b[1]}", "\n";

$dir = sys_get_temp_dir() . '/phlt-interp-cross-' . getmypid();
@mkdir($dir);

$cases = [
    '"{$b[1)]}";',
    '"{$b(1]}";',
    '"{$b[1}";',
    '"{$b->c(1]}";',
    '"{$b[f(1]]}";',
    '"{$b)}";',
    '"{$b[1]]}";',
    "\"x{\$b\n[1)]}\";",
    '"{$b[1 2]}";',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/Parse error: +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo str_replace("\n", '\n', $src), "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
2
"{$b[1)]}";
    Unclosed '[' does not match ')' (line 2)
"{$b(1]}";
    Unclosed '(' does not match ']' (line 2)
"{$b[1}";
    Unclosed '[' does not match '}' (line 2)
"{$b->c(1]}";
    Unclosed '(' does not match ']' (line 2)
"{$b[f(1]]}";
    Unclosed '(' does not match ']' (line 2)
"{$b)}";
    Unclosed '{' does not match ')' (line 2)
"{$b[1]]}";
    Unclosed '{' does not match ']' (line 2)
"x{$b\n[1)]}";
    Unclosed '[' does not match ')' (line 3)
"{$b[1 2]}";
    syntax error, unexpected integer "2", expecting "]" (line 2)
