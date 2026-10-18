--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An output handler that throws at the end-of-request flush is not displayed on the output, and the flush is no trace frame
--FILE--
<?php
// Each case runs in a child interpreter: an output handler throws.
$dir = sys_get_temp_dir() . '/phl_obt_' . getmypid();
@mkdir($dir);
$cases = [
    // at the end-of-request flush: logged, never displayed on the output (a display
    // sent to stderr is written directly), and the flush is no frame
    'final flush'          => 'ob_start(function ($b) { throw new Exception("from ob"); }); echo "x";',
    'final flush, nested'  => 'ob_start(function ($b) { return "[$b]"; }); ob_start(function ($b) { throw new Exception("inner"); }); echo "x";',
    'final flush after exit' => 'register_shutdown_function(function () { echo "sd\n"; }); ob_start(function ($b) { throw new Exception("e"); }); echo "x"; exit(3);',
    // a flush the script asks for is an ordinary call: displayed, ob_end_flush() in the trace
    'ob_end_flush'         => 'ob_start(function ($b) { throw new Exception("from ob"); }); echo "x"; ob_end_flush(); echo "after\n";',
];
foreach ($cases as $name => $code) {
    file_put_contents("$dir/main.php", "<?php\n" . $code . "\n");
    @unlink("$dir/log");
    $lines = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=1 -d html_errors=0 -d error_log=' . escapeshellarg("$dir/log") . ' ' . escapeshellarg("$dir/main.php"), $lines, $rc);
    $log = is_file("$dir/log") ? file_get_contents("$dir/log") : '';
    $log = preg_replace('~^\[[^\]]*\] ~m', '', str_replace("\r\n", "\n", $log));
    $scrub = fn($s) => preg_replace('~(?:\b[A-Za-z]:)?[^\s\x27"(:{]*main\.php~', 'F', $s);
    echo "== $name (exit $rc)\n-- output:\n", $scrub(implode("\n", $lines)), "\n-- log:\n", $scrub(trim($log)), "\n";
}
@unlink("$dir/log"); unlink("$dir/main.php"); rmdir($dir);
--EXPECT--
== final flush (exit 255)
-- output:

-- log:
PHP Fatal error:  Uncaught Exception: from ob in F:2
Stack trace:
#0 [internal function]: {closure:F:2}()
#1 {main}
  thrown in F on line 2
== final flush, nested (exit 255)
-- output:

-- log:
PHP Fatal error:  Uncaught Exception: inner in F:2
Stack trace:
#0 [internal function]: {closure:F:2}()
#1 {main}
  thrown in F on line 2
== final flush after exit (exit 255)
-- output:

-- log:
PHP Fatal error:  Uncaught Exception: e in F:2
Stack trace:
#0 [internal function]: {closure:F:2}()
#1 {main}
  thrown in F on line 2
== ob_end_flush (exit 255)
-- output:
x
Fatal error: Uncaught Exception: from ob in F:2
Stack trace:
#0 [internal function]: {closure:F:2}()
#1 F(2): ob_end_flush()
#2 {main}
  thrown in F on line 2
-- log:
PHP Fatal error:  Uncaught Exception: from ob in F:2
Stack trace:
#0 [internal function]: {closure:F:2}()
#1 F(2): ob_end_flush()
#2 {main}
  thrown in F on line 2
