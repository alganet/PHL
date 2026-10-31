--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compile error in an attribute argument names the declaration line
--FILE--
<?php
$cases = [
    "#[A1(foo())]\nclass C1 {}",
    "#[MyAttribute(...[1, 2, 3])]\n\nfinal\nclass Foo {}",
    "#[A(a: 'A', a: 'A')]\nfunction\nf() {}",
    "class C {\n  #[A(foo())]\n  public\n  function\n  m() {}\n}",
    "function f(\n  #[A(foo())]\n  \$p\n) {}",
    "\$f = #[A(foo())]\n fn() => 1;",
    "#[A(1 +)]\nclass C {}",
];
$dir = sys_get_temp_dir() . '/phl-attrline-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo json_encode($src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
"#[A1(foo())]\nclass C1 {}" => [Fatal error: Constant expression contains invalid operations @3|Stack trace:|#0 {main}] 255
"#[MyAttribute(...[1, 2, 3])]\n\nfinal\nclass Foo {}" => [Fatal error: Cannot use unpacking in attribute argument list @5|Stack trace:|#0 {main}] 255
"#[A(a: 'A', a: 'A')]\nfunction\nf() {}" => [Fatal error: Duplicate named parameter $a @3|Stack trace:|#0 {main}] 255
"class C {\n  #[A(foo())]\n  public\n  function\n  m() {}\n}" => [Fatal error: Constant expression contains invalid operations @5|Stack trace:|#0 {main}] 255
"function f(\n  #[A(foo())]\n  $p\n) {}" => [Fatal error: Constant expression contains invalid operations @4|Stack trace:|#0 {main}] 255
"$f = #[A(foo())]\n fn() => 1;" => [Fatal error: Constant expression contains invalid operations @3|Stack trace:|#0 {main}] 255
"#[A(1 +)]\nclass C {}" => [Parse error: syntax error, unexpected token ")" @2] 255
