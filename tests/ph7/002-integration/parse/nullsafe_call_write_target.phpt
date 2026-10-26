--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nullsafe method call written to is refused as a method's return value
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-nullsafe-call-' . getmypid();
@mkdir($dir);

$cases = [
    '$a ?-> b ( ) = c ;',
    '$v ?-> a -> b ( ) = 1;',
    '$q && $a?->b() = 1;',
    '$a?->b()->c = 1;',
    '$v ?-> $a = 1;',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(?:Fatal|Parse) error: +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
$a ?-> b ( ) = c ;
    Can't use method return value in write context (line 2)
$v ?-> a -> b ( ) = 1;
    Can't use method return value in write context (line 2)
$q && $a?->b() = 1;
    Can't use method return value in write context (line 2)
$a?->b()->c = 1;
    Can't use nullsafe operator in write context (line 2)
$v ?-> $a = 1;
    Can't use nullsafe operator in write context (line 2)
