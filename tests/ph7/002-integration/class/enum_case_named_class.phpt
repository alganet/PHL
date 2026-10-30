--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case named class is php's reserved-constant-name fatal
--FILE--
<?php
$cases = [
    'enum E { case class; }',
    'enum E: int { case A = 1; case Class = 2; }',
    'enum E { case class = 1; }',
    'enum E: int { case class; }',
    'enum E { case class; case x = ; }',
    'enum E { case function; } var_dump(E::function);',
];
$dir = sys_get_temp_dir() . '/phl-enumcaseclass-' . getmypid();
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
enum E { case class; } => [Fatal error: A class constant must not be called 'class'; it is reserved for class name fetching @2|Stack trace:|#0 {main}] 255
enum E: int { case A = 1; case Class = 2; } => [Fatal error: A class constant must not be called 'class'; it is reserved for class name fetching @2|Stack trace:|#0 {main}] 255
enum E { case class = 1; } => [Fatal error: Case class of non-backed enum E must not have a value @2|Stack trace:|#0 {main}] 255
enum E: int { case class; } => [Fatal error: Case class of backed enum E must have a value @2|Stack trace:|#0 {main}] 255
enum E { case class; case x = ; } => [Parse error: syntax error, unexpected token ";" @2] 255
enum E { case function; } var_dump(E::function); => [enum(E::function)] 0
