--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word after enum is refused as the name, before the header is read on
--FILE--
<?php
$cases = [
    'enum clone E {}',
    'enum readonly E {}',
    'enum new E {}',
    'enum print E: int {}',
    'enum clone {}',
    'enum int {}',
    'enum enum { case A; } var_dump(enum::A);',
];
$dir = sys_get_temp_dir() . '/phl-enumrsv-' . getmypid();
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
enum clone E {} => [Parse error: syntax error, unexpected token "clone", expecting identifier @2] 255
enum readonly E {} => [Parse error: syntax error, unexpected token "readonly", expecting identifier @2] 255
enum new E {} => [Parse error: syntax error, unexpected token "new", expecting identifier @2] 255
enum print E: int {} => [Parse error: syntax error, unexpected token "print", expecting identifier @2] 255
enum clone {} => [Parse error: syntax error, unexpected token "clone", expecting identifier @2] 255
enum int {} => [Fatal error: Cannot use "int" as an enum name as it is reserved @2|Stack trace:|#0 {main}] 255
enum enum { case A; } var_dump(enum::A); => [enum(enum::A)] 0
