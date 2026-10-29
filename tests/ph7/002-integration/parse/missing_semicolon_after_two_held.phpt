--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A statement that runs into its block's `}` is php's parse error even after two compile refusals held before it
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-twoheld-" . getmypid();
@mkdir($dir);
foreach ([
    "list ( \$x, [ \$y ] ) = \$arr ; { yield }",
    "list ( \$x, [ \$y ] ) = \$arr ; { yield; }",
    "function f(int \$x = \"a\") {} { yield }",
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
Parse error: syntax error, unexpected token "}" @2
Fatal error: Cannot mix [] and list() @2
Parse error: syntax error, unexpected token "}" @2
