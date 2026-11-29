--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An internal function the engine calls at the end of the script has no active file
--FILE--
<?php
$cases = [
    'register_shutdown_function("explode");',
    'register_shutdown_function("strlen", []);',
    'set_exception_handler("explode"); throw new Exception("x");',
    'register_shutdown_function(function () { explode(); });',
    'register_shutdown_function("var_dump", 1);',
];
$dir = sys_get_temp_dir() . '/phl-noactivefile-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d zend.exception_ignore_args=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/', '/\S*phl-noactivefile-\d+[\\\\\/]t\.php/'], [' @$1', ' @$1', 't.php'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
register_shutdown_function("explode"); => [Fatal error: Uncaught ArgumentCountError: explode() expects at least 2 arguments, 0 given in [no active file]:0|Stack trace:|#0 [internal function]: explode()|#1 {main}|  thrown in [no active file] on line 0] 255
register_shutdown_function("strlen", []); => [Fatal error: Uncaught TypeError: strlen(): Argument #1 ($string) must be of type string, array given in [no active file]:0|Stack trace:|#0 [internal function]: strlen(Array)|#1 {main}|  thrown in [no active file] on line 0] 255
set_exception_handler("explode"); throw new Exception("x"); => [Fatal error: Uncaught ArgumentCountError: explode() expects at least 2 arguments, 1 given in [no active file]:0|Stack trace:|#0 [internal function]: explode(Object(Exception))|#1 {main}|  thrown in [no active file] on line 0] 255
register_shutdown_function(function () { explode(); }); => [Fatal error: Uncaught ArgumentCountError: explode() expects at least 2 arguments, 0 given @2|Stack trace:|#0 t.php(2): explode()|#1 [internal function]: t.php:2}()|#2 {main}|  thrown @2] 255
register_shutdown_function("var_dump", 1); => [int(1)] 0
