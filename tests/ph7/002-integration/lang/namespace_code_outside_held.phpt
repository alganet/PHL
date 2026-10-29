--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
"No code may exist outside of namespace {}" is raised once the file parsed: a syntax error after the code takes its place
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-nsheld-' . getmypid();
@mkdir($dir);
foreach ([
    'namespace N { } echo 1;',
    'namespace N { } echo 1; 1 2;',
    'namespace N { function f ( ) { } } namespace { f ( ) ; } }',
    'namespace N { function f ( ) { } } [ namespace { f ( ) ; }',
] as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -l ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out);
    foreach ($out as $line) {
        if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', $line, $m)) {
            echo $m[1], ": ", $m[2], " @", $m[3], "\n";
            break;
        }
    }
}
unlink("$dir/t.php");
rmdir($dir);
--EXPECT--
Fatal error: No code may exist outside of namespace {} @2
Parse error: syntax error, unexpected integer "2" @2
Parse error: Unmatched '}' @2
Parse error: syntax error, unexpected token "namespace", expecting "]" @2
