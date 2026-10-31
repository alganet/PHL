--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
object or never in a return intersection is refused as an intersection member
--FILE--
<?php
$cases = [
    'interface X {} function f(): X&object {}',
    'interface X {} function f(): never&X {}',
    'interface X {} $f = function (): X&object {};',
    'interface X {} $f = fn(): X&never => 1;',
    'interface X {} abstract class A { abstract function f(): X&object; }',
    'interface X {} function f(): X&object;',
];
$dir = sys_get_temp_dir() . '/phl-obj-inter-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
interface X {} function f(): X&object {} => [Fatal error: Type object cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} function f(): never&X {} => [Fatal error: Type never cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} $f = function (): X&object {}; => [Fatal error: Type object cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} $f = fn(): X&never => 1; => [Fatal error: Type never cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} abstract class A { abstract function f(): X&object; } => [Fatal error: Type object cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} function f(): X&object; => [Parse error: syntax error, unexpected token ";", expecting "{" @2] 255
