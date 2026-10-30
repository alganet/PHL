--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named class declared inside a class body is refused
--FILE--
<?php
$cases = [
    'class T { function foo() { class T2 {} } }',
    'trait T { function foo() { interface I {} } }',
    'class T { function foo() { $f = function () { enum E {} }; } }',
    "class T {\n    public \$p { get { if (1) { final class Q {} } return 1; } }\n}",
    'class T { function foo() { class T2 {} } } $x = ;',
    'class T { function foo() { $o = new class {}; function bar() { return 1; } return bar(); } } function f() { class U {} } echo (new T)->foo(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-nested-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo json_encode($src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
"class T { function foo() { class T2 {} } }" => [Fatal error: Class declarations may not be nested @2|Stack trace:|#0 {main}] 255
"trait T { function foo() { interface I {} } }" => [Fatal error: Class declarations may not be nested @2|Stack trace:|#0 {main}] 255
"class T { function foo() { $f = function () { enum E {} }; } }" => [Fatal error: Class declarations may not be nested @2|Stack trace:|#0 {main}] 255
"class T {\n    public $p { get { if (1) { final class Q {} } return 1; } }\n}" => [Fatal error: Class declarations may not be nested @3|Stack trace:|#0 {main}] 255
"class T { function foo() { class T2 {} } } $x = ;" => [Parse error: syntax error, unexpected token ";" @2] 255
"class T { function foo() { $o = new class {}; function bar() { return 1; } return bar(); } } function f() { class U {} } echo (new T)->foo(), \"\\n\";" => [1] 0
