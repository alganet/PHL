--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
class_alias refuses array, callable and a reserved last segment
--FILE--
<?php
$cases = [
    'class_alias("stdClass", "array");',
    'class_alias("stdClass", "Callable");',
    'class_alias("stdClass", "A\\\\Int");',
    'var_dump(class_alias("stdClass", "int\\\\A"), class_alias("stdClass", "Lists"));',
];
$dir = sys_get_temp_dir() . '/phl-aliasres-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== '' && $l[0] !== '#'));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class_alias("stdClass", "array"); => [Fatal error: Cannot use "array" as a class alias as it is reserved @2|Stack trace:] 255
class_alias("stdClass", "Callable"); => [Fatal error: Cannot use "callable" as a class alias as it is reserved @2|Stack trace:] 255
class_alias("stdClass", "A\\Int"); => [Fatal error: Cannot use "a\int" as a class alias as it is reserved @2|Stack trace:] 255
var_dump(class_alias("stdClass", "int\\A"), class_alias("stdClass", "Lists")); => [bool(true)|bool(true)] 0
