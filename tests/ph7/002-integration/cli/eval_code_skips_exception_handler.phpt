--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI: an exception -r code leaves uncaught skips the exception handler
--DESCRIPTION--
php evaluates -r code, and the -B/-R/-E codes of its stdin loop, with their
exceptions handled by the evaluation itself: one nothing catches is reported
as the fatal it is (exit 255) and the set_exception_handler() handler is not
called -- though it stays installed for a throw from a shutdown function. A
script file, the script on standard input and an -F file hand it to the
handler as usual.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_evalexc_' . getmypid();
mkdir($dir);
$h = 'set_exception_handler(function ($e) { echo "h:", $e->getMessage(), "\n"; });';
file_put_contents("$dir/eh.php", "<?php $h throw new Exception('file');");
file_put_contents("$dir/ft.php", "<?php throw new Exception('F');");
file_put_contents("$dir/in.txt", "x\n");
$cases = [
    ["-r '$h throw new Exception(\"r\");'", null],
    ["-r '$h eval(\"throw new Exception(\\\"ev\\\");\");'", null],
    ["-r '$h register_shutdown_function(function () { throw new Exception(\"sd\"); });'", null],
    ['eh.php', null],
    ['', 'eh.php'],
    ["-B '$h' -R 'throw new Exception(\"R\");' -E 'echo \"E\\n\";'", 'in.txt'],
    ["-B '$h' -F ft.php -E 'echo \"E\\n\";'", 'in.txt'],
];
foreach ($cases as $i => [$args, $stdin]) {
    exec('cd "' . $dir . '" && "' . $bin . '" -n -d display_errors=1 -d log_errors=0 -d html_errors=0 ' . $args
        . ' < ' . ($stdin ?? '/dev/null') . ' 2>&1', $out, $rc);
    echo "case $i ", $stdin ? "< $stdin " : '', "[$rc]\n", implode("\n", $out), "\n";
    $out = [];
}
foreach (['eh.php', 'ft.php', 'in.txt'] as $f) {
    unlink("$dir/$f");
}
rmdir($dir);
?>
--EXPECT--
case 0 [255]

Fatal error: Uncaught Exception: r in Command line code:1
Stack trace:
#0 {main}
  thrown in Command line code on line 1
case 1 [255]

Fatal error: Uncaught Exception: ev in Command line code(1) : eval()'d code:1
Stack trace:
#0 Command line code(1): eval()
#1 {main}
  thrown in Command line code(1) : eval()'d code on line 1
case 2 [0]
h:sd
case 3 [0]
h:file
case 4 < eh.php [0]
h:file
case 5 < in.txt [255]

Fatal error: Uncaught Exception: R in Command line run code:1
Stack trace:
#0 {main}
  thrown in Command line run code on line 1
E
case 6 < in.txt [0]
h:F
E