--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The statement after declare(strict_types=1) is the declare's own body
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-strict-body-' . getmypid();
@mkdir($dir);

$cases = [
    'declare ( strict_types = 1 ) public ;',
    'echo 1; declare ( strict_types = 1 ) public ;',
    'declare ( strict_types = 1 ) ; public ;',
    'declare ( strict_types = 1 ) function f() {}',
    'declare ( strict_types = 1 ) else ;',
    'declare ( strict_types = 1 ) echo 1 ;',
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
declare ( strict_types = 1 ) public ;
    syntax error, unexpected token "public" (line 2)
echo 1; declare ( strict_types = 1 ) public ;
    syntax error, unexpected token "public" (line 2)
declare ( strict_types = 1 ) ; public ;
    syntax error, unexpected token "public", expecting end of file (line 2)
declare ( strict_types = 1 ) function f() {}
    syntax error, unexpected identifier "f", expecting "(" (line 2)
declare ( strict_types = 1 ) else ;
    syntax error, unexpected token "else" (line 2)
declare ( strict_types = 1 ) echo 1 ;
    strict_types declaration must not use block mode (line 2)
