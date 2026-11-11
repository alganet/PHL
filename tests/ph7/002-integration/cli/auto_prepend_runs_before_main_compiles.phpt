--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An auto_prepend_file runs before the main script compiles
--DESCRIPTION--
php compiles each of its scripts just before running it, so the prepend file
has run before the main script's compile starts: what it prints comes before
the main script's parse error, its error handler hears the main script's
compile-time deprecations, its shutdown functions still run after that parse
error, it does not see the main script's functions or classes, a function it
declares makes the MAIN script's declaration the redeclaration, and an exit or
an uncaught throw in it means the main script is never compiled at all.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-auto-order-' . getmypid();
@mkdir($dir);
$files = [
    'pre_handler.php' => '<?php
echo "prepend sees: ", var_export(function_exists("mainfn"), true), " ", var_export(class_exists("MainC", false), true), "\n";
set_error_handler(function ($no, $str, $f, $l) { echo "handler: $no $str @", basename($f), ":$l\n"; return true; });
register_shutdown_function(function () { echo "shutdown ran\n"; });
',
    'pre_declares.php' => '<?php
function f() {}
',
    'pre_exits.php' => '<?php
echo "prepend exits\n"; exit(3);
',
    'pre_throws.php' => '<?php
throw new Exception("from prepend");
',
    'main_deprecated.php' => '<?php
function mainfn(?int $x = null, $y) {}
class MainC {}
echo "main: ", implode(",", array_map("basename", get_included_files())), "\n";
',
    'main_unparsable.php' => '<?php
echo "main\n";
function (
',
    'main_redeclares.php' => '<?php
echo "main\n";
function f() {}
',
];
foreach ($files as $name => $code) {
    file_put_contents("$dir/$name", $code);
}
$cases = [
    ['pre_handler.php', 'main_deprecated.php'],
    ['pre_handler.php', 'main_unparsable.php'],
    ['pre_declares.php', 'main_redeclares.php'],
    ['pre_exits.php', 'main_unparsable.php'],
    ['pre_throws.php', 'main_unparsable.php'],
];
foreach ($cases as [$pre, $main]) {
    $lines = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d error_reporting=-1'
        . ' -d auto_prepend_file=' . escapeshellarg("$dir/$pre") . ' ' . escapeshellarg("$dir/$main") . ' 2>&1', $lines, $rc);
    $text = str_replace([$dir . '/', strtr($dir, '/', '\\') . '\\'], '', implode("\n", $lines));
    echo "-- $pre, $main (exit $rc)\n", trim($text), "\n";
}
foreach ($files as $name => $code) {
    unlink("$dir/$name");
}
rmdir($dir);
?>
--EXPECT--
-- pre_handler.php, main_deprecated.php (exit 0)
prepend sees: false false
handler: 8192 mainfn(): Optional parameter $x declared before required parameter $y is implicitly treated as a required parameter @main_deprecated.php:2
main: main_deprecated.php,pre_handler.php
shutdown ran
-- pre_handler.php, main_unparsable.php (exit 255)
prepend sees: false false

Parse error: Unclosed '(' on line 3 in main_unparsable.php on line 4
shutdown ran
-- pre_declares.php, main_redeclares.php (exit 255)
Fatal error: Cannot redeclare function f() (previously declared in pre_declares.php:2) in main_redeclares.php on line 3
Stack trace:
#0 {main}
-- pre_exits.php, main_unparsable.php (exit 3)
prepend exits
-- pre_throws.php, main_unparsable.php (exit 255)
Fatal error: Uncaught Exception: from prepend in pre_throws.php:2
Stack trace:
#0 {main}
  thrown in pre_throws.php on line 2
