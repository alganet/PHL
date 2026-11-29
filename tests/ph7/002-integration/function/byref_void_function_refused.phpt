--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: a by-reference void function is refused (PHL half)
--DESCRIPTION--
php compiles `function &f(): void` -- a function, a method, an interface or
abstract method, a closure -- with "Returning by reference from a void
function is deprecated": there is nothing to reference, so every such
declaration deprecates. The scope policy removes deprecated surface, so here
the declaration is a compile-time fatal naming the function as php's
deprecation does (a by-reference set hook is refused the same way). A
by-reference function with any other return type works in both engines.
php's half is the _zend twin.
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL half of the twin pair; php's behaviour is in the _zend twin";
}
?>
--FILE--
<?php
$cases = [
    "function" => "function &f(): void {}\necho \"ran\\n\";",
    "method" => "class A { function &m(): void {} }\necho \"ran\\n\";",
    "interface method" => "interface I { function &m(): void; }\necho \"ran\\n\";",
    "closure" => "\$f = function &(): void {};\necho \"ran\\n\";",
    "not void" => "function &g(): ?int { static \$x = 1; return \$x; }\n\$r = &g(); \$r = 2; var_dump(g());",
];
$dir = sys_get_temp_dir() . "/phlt-byref-void-" . getmypid();
@mkdir($dir);
foreach ($cases as $name => $code) {
    file_put_contents("$dir/t.php", "<?php\n$code\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . " -n -d display_errors=1 -d log_errors=0 -d error_reporting=-1 " . escapeshellarg("$dir/t.php") . " 2>&1", $out, $rc);
    $text = str_replace(["$dir/t.php", strtr("$dir/t.php", "/", DIRECTORY_SEPARATOR)], "t.php", implode("\n", $out));
    echo "-- $name (exit $rc)\n", trim($text), "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
-- function (exit 255)
Fatal error: f(): Returning by reference from a void function is not supported in t.php on line 2
Stack trace:
#0 {main}
-- method (exit 255)
Fatal error: A::m(): Returning by reference from a void function is not supported in t.php on line 2
Stack trace:
#0 {main}
-- interface method (exit 255)
Fatal error: I::m(): Returning by reference from a void function is not supported in t.php on line 2
Stack trace:
#0 {main}
-- closure (exit 255)
Fatal error: {closure:t.php:2}(): Returning by reference from a void function is not supported in t.php on line 2
Stack trace:
#0 {main}
-- not void (exit 0)
int(2)
