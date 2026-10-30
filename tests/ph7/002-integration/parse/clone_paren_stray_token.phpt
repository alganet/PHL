--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in clone parentheses with no comma wants nothing
--FILE--
<?php
$cases = [
    'clone ($a $b);',
    'clone (a = 1);',
    'clone (($a) $c);',
    '$x = 1 + clone ($a + 1 $c);',
    'clone ($a, $b $c);',
    '$o->clone ($a $b);',
    '$o = new stdClass; $o->p = 1; $c = clone($o, ["p" => 2]); echo $c->p, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-cloneparen-' . getmypid();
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
clone ($a $b); => [Parse error: syntax error, unexpected variable "$b" @2] 255
clone (a = 1); => [Parse error: syntax error, unexpected token "=" @2] 255
clone (($a) $c); => [Parse error: syntax error, unexpected variable "$c" @2] 255
$x = 1 + clone ($a + 1 $c); => [Parse error: syntax error, unexpected variable "$c" @2] 255
clone ($a, $b $c); => [Parse error: syntax error, unexpected variable "$c", expecting ")" @2] 255
$o->clone ($a $b); => [Parse error: syntax error, unexpected variable "$b", expecting ")" @2] 255
$o = new stdClass; $o->p = 1; $c = clone($o, ["p" => 2]); echo $c->p, "\n"; => [2] 0
