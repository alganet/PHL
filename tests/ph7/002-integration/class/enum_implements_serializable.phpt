--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum cannot implement Serializable
--FILE--
<?php
$cases = [
    'echo "compiled\n"; enum Foo implements Serializable { case A; public function serialize() {} public function unserialize($d) {} }',
    'echo "compiled\n"; interface M extends Serializable {} enum Foo implements M { case A; public function serialize() {} public function unserialize($d) {} }',
    'echo "compiled\n"; enum Foo implements Serializable { case A; }',
    'enum Foo implements JsonSerializable { case A; public function jsonSerialize(): mixed { return 1; } } echo json_encode(Foo::A), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-enumser-' . getmypid();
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
echo "compiled\n"; enum Foo implements Serializable { case A; public function serialize() {} public function unserialize($d) {} } => [compiled|Deprecated: Foo implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) @2|Fatal error: Enum Foo cannot implement the Serializable interface @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; interface M extends Serializable {} enum Foo implements M { case A; public function serialize() {} public function unserialize($d) {} } => [compiled|Deprecated: Foo implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) @2|Fatal error: Enum Foo cannot implement the Serializable interface @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; enum Foo implements Serializable { case A; } => [compiled|Deprecated: Foo implements the Serializable interface, which is deprecated. Implement __serialize() and __unserialize() instead (or in addition, if support for old PHP versions is necessary) @2|Fatal error: Enum Foo must implement 2 abstract methods (Serializable::serialize, Serializable::unserialize) @2|Stack trace:|#0 {main}] 255
enum Foo implements JsonSerializable { case A; public function jsonSerialize(): mixed { return 1; } } echo json_encode(Foo::A), "\n"; => [1] 0
