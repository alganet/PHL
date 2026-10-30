--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A dynamic class constant fetch where a variable is owed names the token after its brace
--FILE--
<?php
$cases = [
    'unset(C::{"A"});',
    'unset(C::{"A"}, $b);',
    '$r = &C::{"A"};',
    'foreach ([1] as C::{$p}) {}',
    '$r = &C::{$p};',
    'unset(C::A);',
];
$dir = sys_get_temp_dir() . '/phl-dynconstnotvar-' . getmypid();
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
unset(C::{"A"}); => [Parse error: syntax error, unexpected token ")", expecting "->" or "?->" or "[" @2] 255
unset(C::{"A"}, $b); => [Parse error: syntax error, unexpected token ",", expecting "->" or "?->" or "[" @2] 255
$r = &C::{"A"}; => [Parse error: syntax error, unexpected token ";", expecting "->" or "?->" or "[" @2] 255
foreach ([1] as C::{$p}) {} => [Parse error: syntax error, unexpected token ")", expecting "->" or "?->" or "[" @2] 255
$r = &C::{$p}; => [Parse error: syntax error, unexpected token ";", expecting "->" or "?->" or "[" @2] 255
unset(C::A); => [Parse error: syntax error, unexpected token ")", expecting "->" or "?->" or "[" @2] 255
