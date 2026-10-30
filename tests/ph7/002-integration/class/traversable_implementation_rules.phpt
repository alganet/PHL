--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class is Traversable through Iterator or IteratorAggregate, never both nor neither
--FILE--
<?php
$cases = [
    'abstract class A implements Iterator, IteratorAggregate {}',
    'abstract class P implements Iterator {} abstract class A extends P implements IteratorAggregate {}',
    'class A implements Traversable {}',
    'abstract class AT implements Traversable {} class N extends AT {}',
    'interface I extends Traversable {} enum E implements I { case A; }',
    'class A implements Traversable {} $x = ;',
    'abstract class AT implements Traversable {} interface J extends Traversable {} echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-travrules-' . getmypid();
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
abstract class A implements Iterator, IteratorAggregate {} => [Fatal error: Class A cannot implement both Iterator and IteratorAggregate at the same time @2|Stack trace:|#0 {main}] 255
abstract class P implements Iterator {} abstract class A extends P implements IteratorAggregate {} => [Fatal error: Class A cannot implement both Iterator and IteratorAggregate at the same time @2|Stack trace:|#0 {main}] 255
class A implements Traversable {} => [Fatal error: Class A must implement interface Traversable as part of either Iterator or IteratorAggregate @0|Stack trace:|#0 {main}] 255
abstract class AT implements Traversable {} class N extends AT {} => [Fatal error: Class N must implement interface Traversable as part of either Iterator or IteratorAggregate @0|Stack trace:|#0 {main}] 255
interface I extends Traversable {} enum E implements I { case A; } => [Fatal error: Enum E must implement interface Traversable as part of either Iterator or IteratorAggregate @0|Stack trace:|#0 {main}] 255
class A implements Traversable {} $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
abstract class AT implements Traversable {} interface J extends Traversable {} echo "ran\n"; => [ran] 0
