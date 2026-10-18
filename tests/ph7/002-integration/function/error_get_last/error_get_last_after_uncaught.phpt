--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
error_get_last() after an uncaught throwable answers the report php recorded, whatever error_reporting says
--FILE--
<?php
// Each case runs in a child interpreter: an uncaught throwable ends the script.
$dir = sys_get_temp_dir() . '/phl_egl_' . getmypid();
@mkdir($dir);
$head = '<?php
register_shutdown_function(function () { echo "last: "; var_export(error_get_last()); echo "\n"; });
';
$cases = [
    'uncaught'       => 'function f() { throw new LogicException("lx"); } f();',
    'chained'        => 'throw new RuntimeException("outer", 3, new Exception("inner"));',
    'internal error' => 'function g(int $x) {} g("a");',
    // recorded whatever error_reporting says; shown only when it holds E_ERROR
    'reporting off'  => 'error_reporting(0); throw new Exception("quiet");',
    'E_ERROR masked' => 'error_reporting(E_ALL & ~E_ERROR); throw new Exception("masked");',
    // an uncaught ParseError is recorded as the E_PARSE it is reported as
    'parse error'    => 'eval("1 +;");',
    // a handled one leaves no record, and a caught one replaces nothing
    'handler'        => 'set_exception_handler(function ($e) { echo "handled\n"; }); throw new Exception("h");',
    'caught'         => 'trigger_error("w", E_USER_WARNING); try { throw new Exception("c"); } catch (Exception $e) {}',
];
foreach ($cases as $name => $code) {
    file_put_contents("$dir/main.php", $head . $code . "\n");
    $lines = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 -d html_errors=0 ' . escapeshellarg("$dir/main.php") . ' 2>&1', $lines, $rc);
    echo "== $name (exit $rc)\n", preg_replace('~[^\s\x27]*main\.php~', 'F', implode("\n", $lines)), "\n";
}
unlink("$dir/main.php"); rmdir($dir);
--EXPECT--
== uncaught (exit 255)

Fatal error: Uncaught LogicException: lx in F:3
Stack trace:
#0 F(3): f()
#1 {main}
  thrown in F on line 3
last: array (
  'type' => 1,
  'message' => 'Uncaught LogicException: lx in F:3
Stack trace:
#0 F(3): f()
#1 {main}
  thrown',
  'file' => 'F',
  'line' => 3,
)
== chained (exit 255)

Fatal error: Uncaught Exception: inner in F:3
Stack trace:
#0 {main}

Next RuntimeException: outer in F:3
Stack trace:
#0 {main}
  thrown in F on line 3
last: array (
  'type' => 1,
  'message' => 'Uncaught Exception: inner in F:3
Stack trace:
#0 {main}

Next RuntimeException: outer in F:3
Stack trace:
#0 {main}
  thrown',
  'file' => 'F',
  'line' => 3,
)
== internal error (exit 255)

Fatal error: Uncaught TypeError: g(): Argument #1 ($x) must be of type int, string given, called in F on line 3 and defined in F:3
Stack trace:
#0 F(3): g()
#1 {main}
  thrown in F on line 3
last: array (
  'type' => 1,
  'message' => 'Uncaught TypeError: g(): Argument #1 ($x) must be of type int, string given, called in F on line 3 and defined in F:3
Stack trace:
#0 F(3): g()
#1 {main}
  thrown',
  'file' => 'F',
  'line' => 3,
)
== reporting off (exit 255)
last: array (
  'type' => 1,
  'message' => 'Uncaught Exception: quiet in F:3
Stack trace:
#0 {main}
  thrown',
  'file' => 'F',
  'line' => 3,
)
== E_ERROR masked (exit 255)
last: array (
  'type' => 1,
  'message' => 'Uncaught Exception: masked in F:3
Stack trace:
#0 {main}
  thrown',
  'file' => 'F',
  'line' => 3,
)
== parse error (exit 255)

Parse error: syntax error, unexpected token ";" in F(3) : eval()'d code on line 1
last: array (
  'type' => 4,
  'message' => 'syntax error, unexpected token ";"',
  'file' => 'F(3) : eval()\'d code',
  'line' => 1,
)
== handler (exit 0)
handled
last: NULL
== caught (exit 0)

Warning: w in F on line 3
last: array (
  'type' => 512,
  'message' => 'w',
  'file' => 'F',
  'line' => 3,
)
