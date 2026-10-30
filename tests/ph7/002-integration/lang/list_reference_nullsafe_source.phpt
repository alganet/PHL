--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference destructure of a nullsafe chain is refused at compile time
--FILE--
<?php
$cases = [
    '[&$y] = $y?->y;',
    '[&$y] = $y?->y->y;',
    'list(&$y) = $y?->y;',
    '[[&$y]] = $y?->y;',
    '[1 => &$y] = $y?->y;',
    '[&$y] = $y?->y();',
    '[&$y] = $y?->y[0];',
    '[&$y] = ($y?->y);',
    '[&$y] = $a?->b ?? 1;',
    '[$y] = $o?->p; var_dump($y);',
    '$a = new stdClass; $a->b = [[1]]; $c = null; [&$y] = $a->b[$c?->d ?? 0]; var_dump($y);',
    'function f($x) { static $s = [1]; return $s; } $b = null; [&$y] = f($b?->c); var_dump($y);',
];
$dir = sys_get_temp_dir() . '/phl-nsref-' . getmypid();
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
[&$y] = $y?->y; => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
[&$y] = $y?->y->y; => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
list(&$y) = $y?->y; => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
[[&$y]] = $y?->y; => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
[1 => &$y] = $y?->y; => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
[&$y] = $y?->y(); => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
[&$y] = $y?->y[0]; => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
[&$y] = ($y?->y); => [Fatal error: Cannot take reference of a nullsafe chain @2|Stack trace:|#0 {main}] 255
[&$y] = $a?->b ?? 1; => [Fatal error: Cannot assign reference to non referenceable value @2|Stack trace:|#0 {main}] 255
[$y] = $o?->p; var_dump($y); => [Warning: Undefined variable $o @2|NULL] 0
$a = new stdClass; $a->b = [[1]]; $c = null; [&$y] = $a->b[$c?->d ?? 0]; var_dump($y); => [int(1)] 0
function f($x) { static $s = [1]; return $s; } $b = null; [&$y] = f($b?->c); var_dump($y); => [Notice: Attempting to set reference to non referenceable value @2|int(1)] 0
