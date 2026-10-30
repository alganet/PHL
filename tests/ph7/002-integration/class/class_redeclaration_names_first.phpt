--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class redeclaration names the class declared first
--FILE--
<?php
$cases = [
    'class stdclass {}',
    'class ARRAYOBJECT {}',
    'interface traversable {}',
    'class Name {} class NAME {}',
    'function f() { class STDCLASS {} } f();',
];
$dir = sys_get_temp_dir() . '/phl-redeclname-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/declared in \S+:(\d+)/', '/^#\d+ \S+\(\d+\): /'], [' @$1', 'declared in F:$1', '#N F: '], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class stdclass {} => [Fatal error: Cannot redeclare class stdClass @2|Stack trace:|#0 {main}] 255
class ARRAYOBJECT {} => [Fatal error: Cannot redeclare class ArrayObject @2|Stack trace:|#0 {main}] 255
interface traversable {} => [Fatal error: Cannot redeclare interface Traversable @2|Stack trace:|#0 {main}] 255
class Name {} class NAME {} => [Fatal error: Cannot redeclare class Name (previously declared in F:2) @2|Stack trace:|#0 {main}] 255
function f() { class STDCLASS {} } f(); => [Fatal error: Cannot redeclare class stdClass @2|Stack trace:|#N F: f()|#1 {main}] 255
