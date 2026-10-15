--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nested destructuring must use its enclosing list's syntax
--DESCRIPTION--
php refuses a `[...]` nested in `list(...)` and the reverse with
"Cannot mix [] and list()", and an `array(...)` target with "Cannot assign
to array(), use [] instead" -- at compile time, so nothing runs.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-list-style-' . getmypid();
@mkdir($dir);
$cases = [
    'list($a, [$b]) = [1, [2]];',
    '[$a, list($b)] = [1, [2]];',
    '[$a, [$b, list($c)]] = [1, [2, [3]]];',
    '[$a, array($b)] = [1, [2]];',
    'list($a, array($b)) = [1, [2]];',
    'foreach ([[1, [2]]] as list($a, [$b])) {}',
    'echo "ran\n"; list("k" => [$b]) = ["k" => [1]];',
    '["k" => $a, list($b)] = [];',
    '[$a, [1, 2][0]] = [1, 2];',
    '[$a, [$b]] = [1, [2]]; list($c, list($d)) = [3, [4]]; [, [$e]] = [0, [5]]; ["x" => [$f]] = ["x" => [6]]; var_dump($a, $b, $c, $d, $e, $f);',
];
$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($file) . ' 2>&1', $out);
    $text = preg_replace('/ in \S+ on line (\d+)/', ' on line $1', implode("\n", $out));
    echo $src, "\n    ", str_replace("\n", "\n    ", trim($text)), "\n";
    unlink($file);
}
rmdir($dir);
?>
--EXPECT--
list($a, [$b]) = [1, [2]];
    Fatal error: Cannot mix [] and list() on line 2
    Stack trace:
    #0 {main}
[$a, list($b)] = [1, [2]];
    Fatal error: Cannot mix [] and list() on line 2
    Stack trace:
    #0 {main}
[$a, [$b, list($c)]] = [1, [2, [3]]];
    Fatal error: Cannot mix [] and list() on line 2
    Stack trace:
    #0 {main}
[$a, array($b)] = [1, [2]];
    Fatal error: Cannot assign to array(), use [] instead on line 2
    Stack trace:
    #0 {main}
list($a, array($b)) = [1, [2]];
    Fatal error: Cannot assign to array(), use [] instead on line 2
    Stack trace:
    #0 {main}
foreach ([[1, [2]]] as list($a, [$b])) {}
    Fatal error: Cannot mix [] and list() on line 2
    Stack trace:
    #0 {main}
echo "ran\n"; list("k" => [$b]) = ["k" => [1]];
    Fatal error: Cannot mix [] and list() on line 2
    Stack trace:
    #0 {main}
["k" => $a, list($b)] = [];
    Fatal error: Cannot mix keyed and unkeyed array entries in assignments on line 2
    Stack trace:
    #0 {main}
[$a, [1, 2][0]] = [1, 2];
    Fatal error: Assignments can only happen to writable values on line 2
    Stack trace:
    #0 {main}
[$a, [$b]] = [1, [2]]; list($c, list($d)) = [3, [4]]; [, [$e]] = [0, [5]]; ["x" => [$f]] = ["x" => [6]]; var_dump($a, $b, $c, $d, $e, $f);
    int(1)
    int(2)
    int(3)
    int(4)
    int(5)
    int(6)
