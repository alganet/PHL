--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Chained comparisons of one precedence group are a parse error
--DESCRIPTION--
php's two comparison groups are non-associative: `== != === !== <> <=>`
and, tighter, `< <= > >=`. Two operators of one group in a row stop at the
second; operators of different groups, or a parenthesized operand, are fine.
`<=>` and `<>` belong to the equality group, not the relational one.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-cmp-chain-' . getmypid();
@mkdir($dir);
$cases = [
    'var_dump(1 == 1 == 1);',
    'var_dump(1 < 2 > 1);',
    'var_dump(1 === 1 !== 0);',
    'var_dump(1 <=> 2 == 0);',
    'var_dump(1 <=> 2 <=> 3);',
    'var_dump(1 <> 2 != 3);',
    'var_dump(1 < 2 <=> 1);',
    'var_dump(1 < 2 == true, 1 <=> 2 < 3);',
    'var_dump((1 == 1) == 1, 1 == (1 == 1));',
    'var_dump(1 + 1 == 2 && 3 > 2 == true);',
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = preg_replace('/ in \S+ on line (\d+)/', ' on line $1', implode("\n", $out));
    echo $src, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
var_dump(1 == 1 == 1);
    Parse error: syntax error, unexpected token "==" on line 2
var_dump(1 < 2 > 1);
    Parse error: syntax error, unexpected token ">" on line 2
var_dump(1 === 1 !== 0);
    Parse error: syntax error, unexpected token "!==" on line 2
var_dump(1 <=> 2 == 0);
    Parse error: syntax error, unexpected token "==" on line 2
var_dump(1 <=> 2 <=> 3);
    Parse error: syntax error, unexpected token "<=>" on line 2
var_dump(1 <> 2 != 3);
    Parse error: syntax error, unexpected token "!=" on line 2
var_dump(1 < 2 <=> 1);
    int(0)
var_dump(1 < 2 == true, 1 <=> 2 < 3);
    bool(true)
    int(0)
var_dump((1 == 1) == 1, 1 == (1 == 1));
    bool(true)
    bool(true)
var_dump(1 + 1 == 2 && 3 > 2 == true);
    bool(true)
