--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a namespace header is php's parse error at its `#[`, wanting the `{`
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-nsattr-" . getmypid();
@mkdir($dir);
foreach (["namespace #[A] { }", "namespace N #[A] { }", "namespace #[A] N;", "namespace A\\B #[C];"] as $src) {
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
Parse error: syntax error, unexpected token "#[", expecting "{" @2
Parse error: syntax error, unexpected token "#[", expecting "{" @2
Parse error: syntax error, unexpected token "#[", expecting "{" @2
Parse error: syntax error, unexpected token "#[", expecting "{" @2
