--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A running exception handler is pushed onto the handler stack, so a restore inside it pops itself back
--FILE--
<?php
// Each case runs in a child interpreter. php pushes the running exception handler
// onto the handler stack while it runs, and pops it back afterwards if the slot is
// still empty -- which an exception thrown by a shutdown function then meets.
$dir = sys_get_temp_dir() . '/phl_xhs_' . getmypid();
@mkdir($dir);
$head = '<?php
function g($e) { echo "g: ", $e->getMessage(), "\n"; }
function k($e) { echo "k: ", $e->getMessage(), "\n"; }
function name($h) { return $h === null ? "none" : (is_string($h) ? $h : "closure"); }
register_shutdown_function(function () { echo "after: ", name(get_exception_handler()), "\n"; throw new Exception("from shutdown"); });
';
$cases = [
    'untouched'       => 'set_exception_handler(function ($e) { echo "h: ", $e->getMessage(), "\n"; });',
    // a handler that restores while it runs pops ITSELF back into place
    'restores itself' => 'set_exception_handler("g"); set_exception_handler(function ($e) { echo "h: ", $e->getMessage(), "\n"; restore_exception_handler(); });',
    'restores twice'  => 'set_exception_handler("g"); set_exception_handler(function ($e) { echo "h: ", $e->getMessage(), "\n"; restore_exception_handler(); restore_exception_handler(); });',
    'installs k'      => 'set_exception_handler(function ($e) { echo "h: ", $e->getMessage(), "\n"; set_exception_handler("k"); });',
    'installs null'   => 'set_exception_handler(function ($e) { echo "h: ", $e->getMessage(), "\n"; set_exception_handler(null); });',
];
foreach ($cases as $name => $code) {
    file_put_contents("$dir/main.php", $head . $code . "\nthrow new Exception('first');\n");
    $lines = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=0 -d log_errors=0 ' . escapeshellarg("$dir/main.php") . ' 2>&1', $lines, $rc);
    echo "== $name (exit $rc)\n", implode("\n", $lines), "\n";
}
unlink("$dir/main.php"); rmdir($dir);
--EXPECT--
== untouched (exit 0)
h: first
after: closure
h: from shutdown
== restores itself (exit 0)
h: first
after: closure
h: from shutdown
== restores twice (exit 0)
h: first
after: g
g: from shutdown
== installs k (exit 0)
h: first
after: k
k: from shutdown
== installs null (exit 255)
h: first
after: none
