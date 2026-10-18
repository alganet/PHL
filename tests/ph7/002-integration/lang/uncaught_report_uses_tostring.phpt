--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught throwable whose class overrides __toString() is reported as that method's answer
--FILE--
<?php
// Each case runs in a child interpreter: an uncaught throwable ends the script.
$dir = sys_get_temp_dir() . '/phl_uts_' . getmypid();
@mkdir($dir);
$head = '<?php
register_shutdown_function(function () { echo "last: ", json_encode(error_get_last()["message"] ?? null), "\n"; });
';
$cases = [
    // an override is the whole report: no class name, no trace
    'override'          => 'class E extends Exception { function __toString(): string { return "custom(" . $this->getMessage() . ")"; } }
        function f() { throw new E("m"); } f();',
    // ...and its $previous chain is not walked
    'override, chained' => 'class E extends Exception { function __toString(): string { return "outer only"; } }
        throw new E("outer", 0, new Exception("inner"));',
    // an override on an INNER link is not asked: the outer one renders the chain
    'inner override'    => 'class E extends Exception { function __toString(): string { return "never"; } }
        throw new RuntimeException("outer", 0, new E("inner"));',
    'empty answer'      => 'class E extends Error { function __toString(): string { echo "called\n"; return ""; } }
        throw new E("m");',
    'multi-line'        => 'class E extends Exception { function __toString(): string { return "two\nlines"; } }
        throw new E("m");',
    // a ParseError SUBCLASS is an ordinary uncaught throwable
    'ParseError child'  => 'class P extends ParseError { function __toString(): string { return "pp"; } }
        throw new P("m");',
];
foreach ($cases as $name => $code) {
    file_put_contents("$dir/main.php", $head . $code . "\n");
    $lines = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 -d html_errors=0 ' . escapeshellarg("$dir/main.php") . ' 2>&1', $lines, $rc);
    echo "== $name (exit $rc)\n", preg_replace('~[^\s\x27"]*main\.php~', 'F', implode("\n", $lines)), "\n";
}
unlink("$dir/main.php"); rmdir($dir);
--EXPECT--
== override (exit 255)

Fatal error: Uncaught custom(m)
  thrown in F on line 4
last: "Uncaught custom(m)\n  thrown"
== override, chained (exit 255)

Fatal error: Uncaught outer only
  thrown in F on line 4
last: "Uncaught outer only\n  thrown"
== inner override (exit 255)

Fatal error: Uncaught E: inner in F:4
Stack trace:
#0 {main}

Next RuntimeException: outer in F:4
Stack trace:
#0 {main}
  thrown in F on line 4
last: "Uncaught E: inner in F:4\nStack trace:\n#0 {main}\n\nNext RuntimeException: outer in F:4\nStack trace:\n#0 {main}\n  thrown"
== empty answer (exit 255)
called

Fatal error: Uncaught
  thrown in F on line 4
last: "Uncaught \n  thrown"
== multi-line (exit 255)

Fatal error: Uncaught two
lines
  thrown in F on line 4
last: "Uncaught two\nlines\n  thrown"
== ParseError child (exit 255)

Fatal error: Uncaught pp
  thrown in F on line 4
last: "Uncaught pp\n  thrown"
