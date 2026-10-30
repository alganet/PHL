--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An = before && is no reference assignment
--FILE--
<?php
$a = 1;
$b = & $a;
$b = 2;
echo $a, "\n";
$cases = [
    '$x = && 1;',
    '$x =&& $y;',
    '$x = & & $y;',
    'f($a = && 1);',
    'class A { const X = && ; }',
];
$dir = sys_get_temp_dir() . '/phl-assignandand-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
2
$x = && 1; => [Parse error: syntax error, unexpected token "&&" @2] 255
$x =&& $y; => [Parse error: syntax error, unexpected token "&&" @2] 255
$x = & & $y; => [Parse error: syntax error, unexpected token "&" @2] 255
f($a = && 1); => [Parse error: syntax error, unexpected token "&&" @2] 255
class A { const X = && ; } => [Parse error: syntax error, unexpected token "&&" @2] 255
