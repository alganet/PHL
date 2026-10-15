--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A missing auto_prepend_file or auto_append_file is a plain fatal in Unknown
--DESCRIPTION--
php opens the auto files around the script, under no function and no frame:
the stream warning reads `Unknown: Failed to open stream: ...` and the refusal
is a plain fatal -- not the Error a `require` throws -- both `in Unknown on
line 0`, and the request stops there with exit status 255. A missing prepend
file keeps the main script from running at all.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-auto-missing-' . getmypid();
@mkdir($dir);
$main = $dir . '/main.php';
$missing = $dir . '/missing.php';
file_put_contents($main, '<?php
register_shutdown_function(function () { $e = error_get_last(); echo "shutdown: ", $e ? $e["type"] . " " . $e["file"] . ":" . $e["line"] : "none", "\n"; });
echo "main\n";
');
foreach (['auto_prepend_file', 'auto_append_file'] as $ini) {
    foreach (['-d display_errors=1 -d log_errors=0', '-d display_errors=0 -d log_errors=1 -d error_log='] as $out) {
        $lines = [];
        exec(escapeshellarg(PHP_BINARY) . ' -n -d include_path=. ' . $out . ' -d ' . $ini . '=' . escapeshellarg($missing)
            . ' ' . escapeshellarg($main) . ' 2>&1', $lines, $rc);
        $text = str_replace([$missing, strtr($missing, '/', '\\')], 'MISSING', implode("\n", $lines));
        echo "-- $ini, ", strpos($out, 'display_errors=1') ? 'display' : 'log', " (exit $rc)\n", trim($text), "\n";
    }
}
unlink($main);
rmdir($dir);
?>
--EXPECT--
-- auto_prepend_file, display (exit 255)
Warning: Unknown: Failed to open stream: No such file or directory in Unknown on line 0

Fatal error: Failed opening required 'MISSING' (include_path='.') in Unknown on line 0
Stack trace:
#0 {main}
-- auto_prepend_file, log (exit 255)
PHP Warning:  Unknown: Failed to open stream: No such file or directory in Unknown on line 0
PHP Fatal error:  Failed opening required 'MISSING' (include_path='.') in Unknown on line 0
Stack trace:
#0 {main}
-- auto_append_file, display (exit 255)
main

Warning: Unknown: Failed to open stream: No such file or directory in Unknown on line 0

Fatal error: Failed opening required 'MISSING' (include_path='.') in Unknown on line 0
Stack trace:
#0 {main}
shutdown: 1 Unknown:0
-- auto_append_file, log (exit 255)
main
PHP Warning:  Unknown: Failed to open stream: No such file or directory in Unknown on line 0
PHP Fatal error:  Failed opening required 'MISSING' (include_path='.') in Unknown on line 0
Stack trace:
#0 {main}
shutdown: 1 Unknown:0
