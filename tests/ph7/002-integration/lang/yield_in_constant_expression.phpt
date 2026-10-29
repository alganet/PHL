--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `yield` in a constant expression is refused as an invalid operation, before the yield's own scope rule
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-yieldconst-" . getmypid();
@mkdir($dir);
foreach ([
    "interface I { const C = yield 1 ; }",
    "class C { public function __construct(private D \$d = new D(yield 1)) {} }",
    "function f(\$a = yield) {}",
    "class K { public \$p = yield 1; }",
    "const C = yield 1;",
] as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . " -n -l " . escapeshellarg("$dir/t.php") . " 2>&1", $out);
    foreach ($out as $line) {
        if (preg_match("/(Fatal error|Parse error): +(.*) in \\S+ on line (\\d+)/", $line, $m)) {
            echo $m[1], ": ", $m[2], " @", $m[3], "\n";
            break;
        }
    }
}
unlink("$dir/t.php");
rmdir($dir);
--EXPECT--
Fatal error: Constant expression contains invalid operations @2
Fatal error: Constant expression contains invalid operations @2
Fatal error: Constant expression contains invalid operations @2
Fatal error: Constant expression contains invalid operations @2
Fatal error: Constant expression contains invalid operations @2
