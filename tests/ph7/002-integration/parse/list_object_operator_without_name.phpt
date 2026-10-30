--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object operator with no member name in an unclosed list names what stands there
--FILE--
<?php
$cases = [
    'list($a, $b ?-> = [1, 2];',
    'list($a, $b -> = [1, 2];',
    '[$c, $d ?-> = $e;',
    '$x = [$c, $d -> 1;',
    'f($c, $d -> = 1;',
    '$o = new stdClass; $o->p = 1; $x = [$o->p, $o?->p]; echo count($x), "\\n";',
];
$dir = sys_get_temp_dir() . '/phl-listmem-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
list($a, $b ?-> = [1, 2]; => [Parse error: syntax error, unexpected token "=", expecting identifier or variable or "{" or "$" @2] 255
list($a, $b -> = [1, 2]; => [Parse error: syntax error, unexpected token "=", expecting identifier or variable or "{" or "$" @2] 255
[$c, $d ?-> = $e; => [Parse error: syntax error, unexpected token "=", expecting identifier or variable or "{" or "$" @2] 255
$x = [$c, $d -> 1; => [Parse error: syntax error, unexpected integer "1", expecting identifier or variable or "{" or "$" @2] 255
f($c, $d -> = 1; => [Parse error: syntax error, unexpected token "=", expecting identifier or variable or "{" or "$" @2] 255
$o = new stdClass; $o->p = 1; $x = [$o->p, $o?->p]; echo count($x), "\n"; => [2] 0
