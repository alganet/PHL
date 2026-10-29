--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modifier run the class body's `}` ends is judged as a property's before the brace is named
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-modrun-' . getmypid();
@mkdir($dir);
foreach ([
    'class Q { public private }',
    'class Q { final final }',
    'class Q { abstract final }',
    'class Q { public(set) private(set) }',
    'class Q { public }',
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
Fatal error: Multiple access type modifiers are not allowed @2
Fatal error: Multiple final modifiers are not allowed @2
Fatal error: Cannot use the final modifier on an abstract property @2
Fatal error: Multiple access type modifiers are not allowed @2
Parse error: syntax error, unexpected token "}", expecting variable @2
