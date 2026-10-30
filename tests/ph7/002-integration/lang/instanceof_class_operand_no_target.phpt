--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment after an instanceof class operand is refused at its operator
--FILE--
<?php
$c = "stdClass";
$o = new stdClass;
var_dump($o instanceof ($g = $c), $g);
if (false !== $p = strpos("ab", "b")) {
    echo $p, "\n";
}
$cases = [
    '$x = $a instanceof $g = 1;',
    '$x = $a instanceof $g += 1;',
    '$x = $a instanceof $g->p = 1;',
    '$x = $a instanceof C::$s = 1;',
    '$x = $a && $b instanceof $g ??= 1;',
];
$dir = sys_get_temp_dir() . '/phl-instofassign-' . getmypid();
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
bool(true)
string(8) "stdClass"
1
$x = $a instanceof $g = 1; => [Parse error: syntax error, unexpected token "=" @2] 255
$x = $a instanceof $g += 1; => [Parse error: syntax error, unexpected token "+=" @2] 255
$x = $a instanceof $g->p = 1; => [Parse error: syntax error, unexpected token "=" @2] 255
$x = $a instanceof C::$s = 1; => [Parse error: syntax error, unexpected token "=" @2] 255
$x = $a && $b instanceof $g ??= 1; => [Parse error: syntax error, unexpected token "??=" @2] 255
