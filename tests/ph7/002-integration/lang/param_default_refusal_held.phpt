--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter default its type refuses is raised once the file parsed: a later syntax error takes its place
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-defheld-" . getmypid();
@mkdir($dir);
foreach ([
    "function f(int \$x = \"a\") {}",
    "function f(int \$x = \"a\") {} 1 2;",
    "class C { } function __construct ( private readonly D \$d = new ( 1 ) ) { } public",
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
function ok(float $x = 1) { return var_export($x, true); }
echo ok(), "\n";
--EXPECT--
Fatal error: Cannot use string as default value for parameter $x of type int @2
Parse error: syntax error, unexpected integer "2" @2
Parse error: syntax error, unexpected token "public", expecting end of file @2
1.0
