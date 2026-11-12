--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: a by-reference set hook deprecates (php half)
--DESCRIPTION--
The php half of property_hook_byref_set_refused.phpt: `&set` compiles with
the void-function deprecation and runs. PHL refuses it (the scope policy).
--SKIPIF--
<?php
if (!function_exists('zend_version')) {
    echo "skip php half of the twin pair; PHL's behaviour is in the non-_zend member";
}
?>
--FILE--
<?php
$cases = [
    "&set block" => "class A { public int \$x { &set { \$this->x = \$value; } } }\n\$a = new A; \$a->x = 5; var_dump(\$a->x);",
    "&set arrow" => "class A { public int \$x { &set => \$value; } }\n\$a = new A; \$a->x = 5; var_dump(\$a->x);",
    "&get" => "class A { public \$x = 1; public \$y { &get { return \$this->x; } } }\n\$a = new A; \$r = &\$a->y; \$r = 2; var_dump(\$a->x);",
];
$dir = sys_get_temp_dir() . "/phlt-byref-set-" . getmypid();
@mkdir($dir);
foreach ($cases as $name => $code) {
    file_put_contents("$dir/t.php", "<?php\n$code\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . " -n -d display_errors=1 -d log_errors=0 -d error_reporting=-1 " . escapeshellarg("$dir/t.php") . " 2>&1", $out, $rc);
    $text = str_replace("$dir/t.php", "t.php", implode("\n", $out));
    echo "-- $name (exit $rc)\n", trim($text), "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
-- &set block (exit 0)
Deprecated: A::$x::set(): Returning by reference from a void function is deprecated in t.php on line 2

Notice: Only variable references should be returned by reference in t.php on line 2
int(5)
-- &set arrow (exit 0)
Deprecated: A::$x::set(): Returning by reference from a void function is deprecated in t.php on line 2

Notice: Only variable references should be returned by reference in t.php on line 2
int(5)
-- &get (exit 0)
int(2)
