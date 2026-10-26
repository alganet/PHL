--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A list() element on a temporary or nullsafe base is not a writable value
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-list-temp-base-' . getmypid();
@mkdir($dir);

$cases = [
    '[$a, "ab"[0]] = [1, 2];',
    '[$a, (new stdClass)->p] = [1, 2];',
    'list($a, (1)[0]) = [1, 2];',
    '["k" => $o?->p] = [1, 2];',
    '[$a, $o?->p[0]] = [1, 2];',
    '[$a, strlen("x")[0]] = [1, 2];',
    '[1, 2][0] = 1;',
    '$o?->p = 1;',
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
[$a, "ab"[0]] = [1, 2];
    Assignments can only happen to writable values (line 2)
[$a, (new stdClass)->p] = [1, 2];
    Assignments can only happen to writable values (line 2)
list($a, (1)[0]) = [1, 2];
    Assignments can only happen to writable values (line 2)
["k" => $o?->p] = [1, 2];
    Assignments can only happen to writable values (line 2)
[$a, $o?->p[0]] = [1, 2];
    Assignments can only happen to writable values (line 2)
[$a, strlen("x")[0]] = [1, 2];
    Cannot use result of built-in function in write context (line 2)
[1, 2][0] = 1;
    Cannot use temporary expression in write context (line 2)
$o?->p = 1;
    Can't use nullsafe operator in write context (line 2)
