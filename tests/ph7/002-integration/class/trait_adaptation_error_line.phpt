--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait adaptation refused at compile time names its use statement line
--FILE--
<?php
$cases = [
    "trait T { function foo() {} }\nclass C {\n  use T {\n    T::foo as abstract;\n  }\n}",
    "trait T { function foo() {} }\nclass C {\n  use T {\n    T::foo insteadof static;\n  }\n}",
    "trait T { function foo() {} }\nclass C {\n  use\n  T\n  {\n    self::foo insteadof T;\n  }\n}",
];
$dir = sys_get_temp_dir() . '/phl-traitline-' . getmypid();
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
"trait T { function foo() {} }\nclass C {\n  use T {\n    T::foo as abstract;\n  }\n}" => [Fatal error: Cannot use "abstract" as method modifier in trait alias @4|Stack trace:|#0 {main}] 255
"trait T { function foo() {} }\nclass C {\n  use T {\n    T::foo insteadof static;\n  }\n}" => [Fatal error: Cannot use "static" as trait name, as it is reserved @4|Stack trace:|#0 {main}] 255
"trait T { function foo() {} }\nclass C {\n  use\n  T\n  {\n    self::foo insteadof T;\n  }\n}" => [Fatal error: Cannot use "self" as trait name, as it is reserved @5|Stack trace:|#0 {main}] 255
