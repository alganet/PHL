--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An exception handler that exits, throws or fatals ends the script its own way; the exception it was handed is not reported
--FILE--
<?php
// Each case runs in a child interpreter: the exception handler is where it ends.
$dir = sys_get_temp_dir() . '/phl_xh_' . getmypid();
@mkdir($dir);
$head = '<?php
register_shutdown_function(function () { echo "shutdown, last: ", json_encode(error_get_last()["message"] ?? null), "\n"; });
';
$cases = [
    'handler returns'  => 'set_exception_handler(function ($e) { echo "handled ", $e->getMessage(), "\n"; });
        throw new Exception("first");',
    // exit() in the handler: its status stands, and the exception is not reported
    'handler exits'    => 'set_exception_handler(function ($e) { echo "handled ", $e->getMessage(), "\n"; exit(7); });
        throw new Exception("first");',
    // a throw from the handler is the one reported; the one it was handed is not
    'handler throws'   => 'set_exception_handler(function ($e) { echo "handled ", $e->getMessage(), "\n"; throw new Exception("again"); });
        throw new Exception("first");',
    'handler chains'   => 'set_exception_handler(function ($e) { throw new LogicException("wrapped", 0, $e); });
        throw new Exception("first");',
    'handler fatals'   => 'set_exception_handler(function ($e) { echo "handled\n"; eval("function strlen() {}"); });
        throw new Exception("first");',
    'handler catches'  => 'set_exception_handler(function ($e) { try { throw new Exception("inner"); } catch (Exception $x) { echo "caught ", $x->getMessage(), "\n"; } });
        throw new Exception("first");',
];
foreach ($cases as $name => $code) {
    file_put_contents("$dir/main.php", $head . $code . "\n");
    $lines = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 -d html_errors=0 ' . escapeshellarg("$dir/main.php") . ' 2>&1', $lines, $rc);
    echo "== $name (exit $rc)\n", preg_replace('~(?:\b[A-Za-z]:)?[^\s\x27"(:{]*main\.php~', 'F', implode("\n", $lines)), "\n";
}
unlink("$dir/main.php"); rmdir($dir);
--EXPECT--
== handler returns (exit 0)
handled first
shutdown, last: null
== handler exits (exit 7)
handled first
shutdown, last: null
== handler throws (exit 255)
handled first

Fatal error: Uncaught Exception: again in F:3
Stack trace:
#0 [internal function]: {closure:F:3}()
#1 {main}
  thrown in F on line 3
shutdown, last: "Uncaught Exception: again in F:3\nStack trace:\n#0 [internal function]: {closure:F:3}()\n#1 {main}\n  thrown"
== handler chains (exit 255)

Fatal error: Uncaught Exception: first in F:4
Stack trace:
#0 {main}

Next LogicException: wrapped in F:3
Stack trace:
#0 [internal function]: {closure:F:3}()
#1 {main}
  thrown in F on line 3
shutdown, last: "Uncaught Exception: first in F:4\nStack trace:\n#0 {main}\n\nNext LogicException: wrapped in F:3\nStack trace:\n#0 [internal function]: {closure:F:3}()\n#1 {main}\n  thrown"
== handler fatals (exit 255)
handled

Fatal error: Cannot redeclare function strlen() in F(3) : eval()'d code on line 1
Stack trace:
#0 [internal function]: {closure:F:3}()
#1 {main}
shutdown, last: "Cannot redeclare function strlen()"
== handler catches (exit 0)
caught inner
shutdown, last: null
