--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A spread in a destructuring is refused
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-list-spread-' . getmypid();
@mkdir($dir);

$cases = [
    '[ $a, ...$b ] = [1, 2];',
    'list( $a, ...$b ) = [1, 2];',
    '[ $a, [ ...$c ] ] = [1, [2]];',
    'foreach ([[1]] as [ ...$x ]) {}',
    '[ $a, ...$b ] = [1, 2]; function f( }',
    '$x = [ ...[1, 2] ];',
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
[ $a, ...$b ] = [1, 2];
    Spread operator is not supported in assignments (line 2)
list( $a, ...$b ) = [1, 2];
    Spread operator is not supported in assignments (line 2)
[ $a, [ ...$c ] ] = [1, [2]];
    Spread operator is not supported in assignments (line 2)
foreach ([[1]] as [ ...$x ]) {}
    Spread operator is not supported in assignments (line 2)
[ $a, ...$b ] = [1, 2]; function f( }
    Unclosed '(' does not match '}' (line 2)
$x = [ ...[1, 2] ];
    accepted
