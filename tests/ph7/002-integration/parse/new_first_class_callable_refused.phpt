--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The first-class callable syntax on new is refused
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-new-fcc-' . getmypid();
@mkdir($dir);

$cases = [
    '$o = new A(...);',
    '$o = new $c(...);',
    '$o = new class(...) {};',
    "\$o = new\nclass(\n...) {};",
    '$f = strlen(...);',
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
$o = new A(...);
    Cannot create Closure for new expression (line 2)
$o = new $c(...);
    Cannot create Closure for new expression (line 2)
$o = new class(...) {};
    Cannot create Closure for new expression (line 2)
$o = new
class(
...) {};
    Cannot create Closure for new expression (line 3)
$f = strlen(...);
    accepted
