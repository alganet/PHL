--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute error inside a function body names the declaration it belongs to
--FILE--
<?php
$cases = [
    "function f() {\n#[Foo(...)]\nclass Test {}\n}",
    "\$f = function () {\n#[Foo(...)]\nclass Test {}\n};",
    "assert(function () {\n#[Foo(...)]\nclass Test {}\n});",
    "class K { function m() {\n\n#[Foo(...)]\nclass Test {}\n} }",
    "#[A]\nfunction f() {\n#[Foo(...)]\nclass Test {}\n}",
    "function f() {\n#[Foo(...)]\nfunction g() {}\n}",
];
$dir = sys_get_temp_dir() . '/phl-attrline-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo str_replace("\n", " / ", $src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
function f() { / #[Foo(...)] / class Test {} / } => [Fatal error: Cannot create Closure as attribute argument @4|Stack trace:|#0 {main}] 255
$f = function () { / #[Foo(...)] / class Test {} / }; => [Fatal error: Cannot create Closure as attribute argument @4|Stack trace:|#0 {main}] 255
assert(function () { / #[Foo(...)] / class Test {} / }); => [Fatal error: Cannot create Closure as attribute argument @4|Stack trace:|#0 {main}] 255
class K { function m() { /  / #[Foo(...)] / class Test {} / } } => [Fatal error: Class declarations may not be nested @5|Stack trace:|#0 {main}] 255
#[A] / function f() { / #[Foo(...)] / class Test {} / } => [Fatal error: Cannot create Closure as attribute argument @5|Stack trace:|#0 {main}] 255
function f() { / #[Foo(...)] / function g() {} / } => [Fatal error: Cannot create Closure as attribute argument @4|Stack trace:|#0 {main}] 255
