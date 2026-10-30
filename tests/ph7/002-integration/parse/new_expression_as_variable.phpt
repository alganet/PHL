--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new expression where a variable is wanted names what follows it
--FILE--
<?php
$cases = [
    'unset(new ArrayObject());',
    'unset(new A);',
    'unset(new A(1, 2), $b);',
    'unset(new class {});',
    '$x = &new A();',
    '++new A();',
    '$o = new ArrayObject([1, 2]); unset($o[0]); echo count($o), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-unsetnew-' . getmypid();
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
unset(new ArrayObject()); => [Parse error: syntax error, unexpected token ")", expecting "->" or "?->" or "[" @2] 255
unset(new A); => [Parse error: syntax error, unexpected token ")", expecting "(" @2] 255
unset(new A(1, 2), $b); => [Parse error: syntax error, unexpected token ",", expecting "->" or "?->" or "[" @2] 255
unset(new class {}); => [Parse error: syntax error, unexpected token ")", expecting "->" or "?->" or "[" @2] 255
$x = &new A(); => [Parse error: syntax error, unexpected token ";", expecting "->" or "?->" or "[" @2] 255
++new A(); => [Parse error: syntax error, unexpected token ";", expecting "->" or "?->" or "[" @2] 255
$o = new ArrayObject([1, 2]); unset($o[0]); echo count($o), "\n"; => [1] 0
