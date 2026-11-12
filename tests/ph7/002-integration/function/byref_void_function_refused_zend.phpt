--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: a by-reference void function deprecates (php half)
--DESCRIPTION--
The php half of byref_void_function_refused.phpt: each form compiles with the
deprecation and runs. PHL refuses them (the scope policy).
--SKIPIF--
<?php
if (!function_exists('zend_version')) {
    echo "skip php half of the twin pair; PHL's behaviour is in the non-_zend member";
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
    $text = str_replace(["$dir/t.php", "$dir" . DIRECTORY_SEPARATOR . "t.php"], "t.php", implode("\n", $out));
    echo "-- $name (exit $rc)\n", trim($text), "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
-- function (exit 0)
Deprecated: f(): Returning by reference from a void function is deprecated in t.php on line 2
ran
-- method (exit 0)
Deprecated: A::m(): Returning by reference from a void function is deprecated in t.php on line 2
ran
-- interface method (exit 0)
Deprecated: I::m(): Returning by reference from a void function is deprecated in t.php on line 2
ran
-- closure (exit 0)
Deprecated: {closure:t.php:2}(): Returning by reference from a void function is deprecated in t.php on line 2
ran
-- not void (exit 0)
int(2)
