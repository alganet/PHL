--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set hook's parameter refusals are raised once the file parsed: a syntax error in a hook body takes their place
--FILE--
<?php
$dir = sys_get_temp_dir() . "/phl-hookheld-" . getmypid();
@mkdir($dir);
foreach ([
    "class H { public \$p { set ( string \$v ) { } } }",
    "class H { public \$p { set ( string \$v ) { 1 2; } } }",
    "class H { public int \$p { set ( int \$v = 1 ) { } } }",
    "class H { public int \$p { set ( int \$v = 1 ) { } get { \$z \$this; } } }",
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
Fatal error: Type of parameter $v of hook H::$p::set must be compatible with property type @2
Parse error: syntax error, unexpected integer "2" @2
Fatal error: Parameter $v of set hook H::$p must not have a default value @2
Parse error: syntax error, unexpected variable "$this" @2
