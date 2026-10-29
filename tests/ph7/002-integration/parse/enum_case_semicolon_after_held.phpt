--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum case value with no `;` is php's parse error even after a compile refusal held earlier in the file
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-caseheld-" . getmypid();
@mkdir($dir);
foreach ([
    "function f(int \$x = \"a\") {} enum E { case A = 1 }",
    "function f(int \$x = \"a\") {} enum E: int { case A = 1 }",
    "function f(int \$x = \"a\") {} enum E: int { case A = 1; }",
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
Parse error: syntax error, unexpected token "}", expecting ";" @2
Parse error: syntax error, unexpected token "}", expecting ";" @2
Fatal error: Cannot use string as default value for parameter $x of type int @2
