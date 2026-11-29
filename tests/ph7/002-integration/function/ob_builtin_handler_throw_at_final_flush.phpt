--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An internal function used as an output handler throwing at the final flush has no active file
--DESCRIPTION--
php runs the end-of-request flush with no PHP frame under it, so an internal
function used as the handler is an `[internal function]` frame and what it
raises is `in [no active file]:0` -- nested buffers included. A flush the
script asks for (ob_end_flush()) is a call made from the script, which names
its line. Here the final flush named the script's last line, as if the
script had called it.
--FILE--
<?php
$cases = [
    'final flush' => "ob_start('array_sum');\necho 'x';",
    'nested, final flush' => "ob_start('str_repeat');\nob_start('array_sum');\necho 'x';",
    'ob_end_flush()' => "ob_start('array_sum');\necho 'x';\nob_end_flush();",
];
$dir = sys_get_temp_dir() . '/phlt-ob-builtin-' . getmypid();
@mkdir($dir);
foreach ($cases as $name => $code) {
    file_put_contents("$dir/t.php", "<?php\n$code\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=stderr -d log_errors=0'
        . ' -d zend.exception_ignore_args=0 -d zend.exception_string_param_max_len=15 '
        . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $text = str_replace(["$dir/t.php", strtr("$dir/t.php", '/', DIRECTORY_SEPARATOR)], 't.php', implode("\n", $out));
    echo "-- $name (exit $rc)\n", trim($text), "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
-- final flush (exit 255)
Fatal error: Uncaught ArgumentCountError: array_sum() expects exactly 1 argument, 2 given in [no active file]:0
Stack trace:
#0 [internal function]: array_sum('x', 9)
#1 {main}
  thrown in [no active file] on line 0
-- nested, final flush (exit 255)
Fatal error: Uncaught ArgumentCountError: array_sum() expects exactly 1 argument, 2 given in [no active file]:0
Stack trace:
#0 [internal function]: array_sum('x', 9)
#1 {main}
  thrown in [no active file] on line 0
-- ob_end_flush() (exit 255)
xFatal error: Uncaught ArgumentCountError: array_sum() expects exactly 1 argument, 2 given in t.php:4
Stack trace:
#0 [internal function]: array_sum('x', 9)
#1 t.php(4): ob_end_flush()
#2 {main}
  thrown in t.php on line 4
