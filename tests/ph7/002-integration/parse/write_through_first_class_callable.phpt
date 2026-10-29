--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write through a first-class callable is refused compiling, whatever it names
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-fcc-write-' . getmypid();
@mkdir($dir);

$cases = [
    'f(...)->x = 1;',
    'f(...)[0] = 1;',
    '$o->m(...)->x = 1;',
    'A::m(...)->x = 1;',
    'f(...)->x++;',
    '$c = strlen(...); echo $c("ab");',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ': ' . $m[2] . ' (line ' . $m[3] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
f(...)->x = 1;
    Fatal error: Cannot use result of built-in function in write context (line 2)
f(...)[0] = 1;
    Fatal error: Cannot use result of built-in function in write context (line 2)
$o->m(...)->x = 1;
    Fatal error: Cannot use result of built-in function in write context (line 2)
A::m(...)->x = 1;
    Fatal error: Cannot use result of built-in function in write context (line 2)
f(...)->x++;
    Fatal error: Cannot use result of built-in function in write context (line 2)
$c = strlen(...); echo $c("ab");
    accepted
