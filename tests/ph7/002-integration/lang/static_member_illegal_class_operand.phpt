--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `::` class operand that folds to anything but a string is php's compile fatal: "Illegal class name", or for `::class` the folded type
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-dcillegal-' . getmypid();
@mkdir($dir);
foreach ([
    '$x = (2)::B;',
    '$x = (1 + 1)::f();',
    '$x = [1]::B;',
    '$x = ((int) "1")::$p;',
    '$x = ((int) "1")::B;',
    '$x = (null)::class;',
    '$x = (1 + 1)::class;',
    '$x = (2)::class;',
    "\$x = (\n    2\n)::B;",
    '$x = new ((int) "5");',
    '$x = ("A" . "B")::B;',
] as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -l ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out);
    $said = "ok";
    foreach ($out as $line) {
        if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', $line, $m)) {
            $said = "$m[1]: $m[2] @$m[3]";
            break;
        }
    }
    echo $said, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
--EXPECT--
Fatal error: Illegal class name @2
Fatal error: Illegal class name @2
Fatal error: Illegal class name @2
ok
Fatal error: Illegal class name @2
Fatal error: Cannot use "::class" on null @2
Fatal error: Cannot use "::class" on int @2
Fatal error: Illegal class name @2
Fatal error: Illegal class name @3
ok
ok
