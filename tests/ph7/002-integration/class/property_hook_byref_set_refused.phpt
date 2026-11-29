--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: a by-reference set hook is refused (PHL half)
--DESCRIPTION--
php accepts `&set` with "Returning by reference from a void function is
deprecated": a set hook returns nothing, so every one that compiles
deprecates, and assigning through it adds "Only variable references should be
returned by reference". The scope policy removes deprecated surface, so here
the declaration is a compile-time fatal. A by-reference get hook is no
deprecation and works in both engines. php's half is the _zend twin.
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL half of the twin pair; php's behaviour is in the _zend twin";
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
    $text = str_replace(["$dir/t.php", strtr("$dir/t.php", "/", DIRECTORY_SEPARATOR)], "t.php", implode("\n", $out));
    echo "-- $name (exit $rc)\n", trim($text), "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
-- &set block (exit 255)
Fatal error: By-reference property hooks are not supported for A::$x in t.php on line 2
Stack trace:
#0 {main}
-- &set arrow (exit 255)
Fatal error: By-reference property hooks are not supported for A::$x in t.php on line 2
Stack trace:
#0 {main}
-- &get (exit 0)
int(2)
