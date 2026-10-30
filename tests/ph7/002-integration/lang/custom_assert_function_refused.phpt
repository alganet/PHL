--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A function named assert is refused in any namespace
--FILE--
<?php
$cases = [
    'namespace FooBar; function assert() {}',
    'function ASSERT() {}',
    'namespace A; if (1) { function assert() {} }',
    'namespace A; function assert() {} $x = ;',
    'class C { function assert() { return "method"; } } echo (new C)->assert(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-assertfn-' . getmypid();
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
namespace FooBar; function assert() {} => [Fatal error: Defining a custom assert() function is not allowed, as the function has special semantics @2|Stack trace:|#0 {main}] 255
function ASSERT() {} => [Fatal error: Defining a custom assert() function is not allowed, as the function has special semantics @2|Stack trace:|#0 {main}] 255
namespace A; if (1) { function assert() {} } => [Fatal error: Defining a custom assert() function is not allowed, as the function has special semantics @2|Stack trace:|#0 {main}] 255
namespace A; function assert() {} $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class C { function assert() { return "method"; } } echo (new C)->assert(), "\n"; => [method] 0
