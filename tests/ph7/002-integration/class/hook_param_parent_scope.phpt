--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parent type on a set hook parameter with no parent class is the scope fatal, not a syntax error
--FILE--
<?php
$cases = [
    'class P { public string $p { set(parent $v) {} } }',
    'class P { public string $p { set(parent $v) {} } } $x = ;',
    'class B {} class P extends B { public B $p { set(parent $v) { echo get_class($v), "\n"; } } } $o = new P; $o->p = new B;',
];
$dir = sys_get_temp_dir() . '/phl-hookparent-' . getmypid();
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
class P { public string $p { set(parent $v) {} } } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
class P { public string $p { set(parent $v) {} } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class B {} class P extends B { public B $p { set(parent $v) { echo get_class($v), "\n"; } } } $o = new P; $o->p = new B; => [B] 0
