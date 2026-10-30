--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A held hook fatal in a class body the file ends in reads on to php's syntax error
--FILE--
<?php
$cases = [
    'class P { public string $p { set ($v) { } } and',
    'class P { public string $p { get { return 1; } set ($v) { } } )',
    'class P { public string $p { set (&$v) { } } and',
    'class P { public string $p { set ($v) { ::class } }',
    'abstract class P { public abstract $p { get => 1; } and',
    'class P { public string $p { set ($v) { } } }',
];
$dir = sys_get_temp_dir() . '/phl-hookholdparseonly-' . getmypid();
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
class P { public string $p { set ($v) { } } and => [Parse error: syntax error, unexpected token "and", expecting "function" @2] 255
class P { public string $p { get { return 1; } set ($v) { } } ) => [Parse error: Unclosed '{' does not match ')' @2] 255
class P { public string $p { set (&$v) { } } and => [Parse error: syntax error, unexpected token "and", expecting "function" @2] 255
class P { public string $p { set ($v) { ::class } } => [Parse error: syntax error, unexpected token "::" @2] 255
abstract class P { public abstract $p { get => 1; } and => [Parse error: syntax error, unexpected token "and", expecting "function" @2] 255
class P { public string $p { set ($v) { } } } => [Fatal error: Type of parameter $v of hook P::$p::set must be compatible with property type @2|Stack trace:|#0 {main}] 255
