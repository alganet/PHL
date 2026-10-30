--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class declaration run a second time is php's redeclaration fatal
--FILE--
<?php
$cases = [
    'function test() { class A {} } test(); echo "once\n"; test(); echo "never\n";',
    'for ($i = 0; $i < 2; $i++) { if (1) { interface I {} } }',
    'function f() { enum E {} } f(); f();',
    'function f() { class B {} } register_shutdown_function(function () { echo "shutdown\n"; }); f(); f();',
    'for ($i = 0; $i < 2; $i++) { $o = new class {}; } echo "anonymous ok\n";',
];
$dir = sys_get_temp_dir() . '/phl-redecl-' . getmypid();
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
function test() { class A {} } test(); echo "once\n"; test(); echo "never\n"; => [once|Fatal error: Cannot redeclare class A (previously declared in F:2) @2|Stack trace:|#N F: test()|#1 {main}] 255
for ($i = 0; $i < 2; $i++) { if (1) { interface I {} } } => [Fatal error: Cannot redeclare interface I (previously declared in F:2) @2|Stack trace:|#0 {main}] 255
function f() { enum E {} } f(); f(); => [Fatal error: Cannot redeclare enum E (previously declared in F:2) @2|Stack trace:|#N F: f()|#1 {main}] 255
function f() { class B {} } register_shutdown_function(function () { echo "shutdown\n"; }); f(); f(); => [Fatal error: Cannot redeclare class B (previously declared in F:2) @2|Stack trace:|#N F: f()|#1 {main}|shutdown] 255
for ($i = 0; $i < 2; $i++) { $o = new class {}; } echo "anonymous ok\n"; => [anonymous ok] 0
