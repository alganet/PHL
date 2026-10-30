--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Only an enum may implement UnitEnum or BackedEnum
--FILE--
<?php
$cases = [
    'class Foo implements UnitEnum {}',
    'abstract class Foo implements BackedEnum {}',
    'interface I extends BackedEnum {} class Foo implements I {}',
    'class Foo implements UnitEnum {} $x = ;',
    'interface I extends UnitEnum {} enum E implements I { case A; } var_dump(E::A instanceof UnitEnum);',
];
$dir = sys_get_temp_dir() . '/phl-nonenum-' . getmypid();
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
class Foo implements UnitEnum {} => [Fatal error: Non-enum class Foo cannot implement interface UnitEnum @2|Stack trace:|#0 {main}] 255
abstract class Foo implements BackedEnum {} => [Fatal error: Non-enum class Foo cannot implement interface BackedEnum @2|Stack trace:|#0 {main}] 255
interface I extends BackedEnum {} class Foo implements I {} => [Fatal error: Non-enum class Foo cannot implement interface UnitEnum @2|Stack trace:|#0 {main}] 255
class Foo implements UnitEnum {} $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
interface I extends UnitEnum {} enum E implements I { case A; } var_dump(E::A instanceof UnitEnum); => [bool(true)] 0
