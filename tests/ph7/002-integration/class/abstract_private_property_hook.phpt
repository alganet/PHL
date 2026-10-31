--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract hook of a private property is refused
--FILE--
<?php
$cases = [
    'class T { private abstract $p { get; } }',
    'abstract class T { abstract private $p { get; set; } }',
    'abstract class T { private abstract $p { get => 1; set; } }',
    'trait T { private abstract $p { get; } }',
    'abstract class T { private abstract $p { final get; } }',
    'abstract class T { protected abstract $p { get; } } echo "protected is fine\n";',
];
$dir = sys_get_temp_dir() . '/phl-hookpriv-' . getmypid();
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
class T { private abstract $p { get; } } => [Fatal error: Property hook cannot be both abstract and private @2|Stack trace:|#0 {main}] 255
abstract class T { abstract private $p { get; set; } } => [Fatal error: Property hook cannot be both abstract and private @2|Stack trace:|#0 {main}] 255
abstract class T { private abstract $p { get => 1; set; } } => [Fatal error: Property hook cannot be both abstract and private @2|Stack trace:|#0 {main}] 255
trait T { private abstract $p { get; } } => [Fatal error: Property hook cannot be both abstract and private @2|Stack trace:|#0 {main}] 255
abstract class T { private abstract $p { final get; } } => [Fatal error: Property hook cannot be both final and private @2|Stack trace:|#0 {main}] 255
abstract class T { protected abstract $p { get; } } echo "protected is fine\n"; => [protected is fine] 0
