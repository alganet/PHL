--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructuring entry that opens with "=>" is a parse error naming the arrow
--DESCRIPTION--
`list(=> $b)` has an entry with no key, which php's grammar refuses before
any compile-time rule about keyed and empty entries is reached: the arrow
is the unexpected token, and the list wants its own closer -- `)` for
list(), `]` for the short form, at any depth and as a foreach target.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-list-arrow-' . getmypid();
@mkdir($dir);
$cases = [
    'list(=> $b) = [1];',
    '[=> $b] = [1];',
    'list(\'a\' => $a, => $b) = [1];',
    'list($a, => $b) = [1];',
    '[$a, [=> $b]] = [1, [2]];',
    'list($a, list(=> $b)) = [1, [2]];',
    'foreach ([[1]] as [=> $a]) {}',
    'foreach ([[1]] as list(=> $a)) {}',
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = implode("\n", $out);
    echo $src, "\n    ", preg_match('/Parse error: +(.*) in .* on line (\d+)/', $text, $m)
        ? "$m[1] (line $m[2])" : 'accepted', "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
list(=> $b) = [1];
    syntax error, unexpected token "=>", expecting ")" (line 2)
[=> $b] = [1];
    syntax error, unexpected token "=>", expecting "]" (line 2)
list('a' => $a, => $b) = [1];
    syntax error, unexpected token "=>", expecting ")" (line 2)
list($a, => $b) = [1];
    syntax error, unexpected token "=>", expecting ")" (line 2)
[$a, [=> $b]] = [1, [2]];
    syntax error, unexpected token "=>", expecting "]" (line 2)
list($a, list(=> $b)) = [1, [2]];
    syntax error, unexpected token "=>", expecting ")" (line 2)
foreach ([[1]] as [=> $a]) {}
    syntax error, unexpected token "=>", expecting "]" (line 2)
foreach ([[1]] as list(=> $a)) {}
    syntax error, unexpected token "=>", expecting ")" (line 2)
