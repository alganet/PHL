--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant type cut short is a syntax error at the token it cannot take
--FILE--
<?php
$cases = [
    'class A { const ? = 1; }',
    'class A { const ?| X = 1; }',
    'class A { const int&? X = 1; }',
    'class A { const ? }',
    'class A { const ?int X = null; } var_dump(A::X);',
];
$dir = sys_get_temp_dir() . '/phl-consttypeword-' . getmypid();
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
class A { const ? = 1; } => [Parse error: syntax error, unexpected token "=" @2] 255
class A { const ?| X = 1; } => [Parse error: syntax error, unexpected token "|" @2] 255
class A { const int&? X = 1; } => [Parse error: syntax error, unexpected token "?" @2] 255
class A { const ? } => [Parse error: syntax error, unexpected token "}" @2] 255
class A { const ?int X = null; } var_dump(A::X); => [NULL] 0
