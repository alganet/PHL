--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum implementing Throwable is refused in its own words
--FILE--
<?php
$cases = [
    'enum Foo implements Throwable { case A; }',
    'interface I extends Throwable {} enum Foo implements I { case A; }',
    'class Foo implements Throwable {}',
];
$dir = sys_get_temp_dir() . '/phl-enumthrow-' . getmypid();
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
enum Foo implements Throwable { case A; } => [Fatal error: Enum Foo cannot implement interface Throwable @2|Stack trace:|#0 {main}] 255
interface I extends Throwable {} enum Foo implements I { case A; } => [Fatal error: Enum Foo cannot implement interface Throwable @2|Stack trace:|#0 {main}] 255
class Foo implements Throwable {} => [Fatal error: Class Foo cannot implement interface Throwable, extend Exception or Error instead @2|Stack trace:|#0 {main}] 255
