--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
self, parent or static qualifying a trait adaptation rule is the reserved trait name fatal
--FILE--
<?php
$cases = [
    'class B extends A { use T { self::h insteadof U; } }',
    'class B extends A { use T { parent::h as g; } }',
    'class B { use T { STATIC::h insteadof U; } }',
    'class B { use T { f as g; Self::h as k; } }',
    'class B { use T { self::h insteadof U; } } $x = ;',
    'trait T { function h() { return 1; } } class B { use T { T::h as g; } } echo (new B)->g(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-traitscopeword-' . getmypid();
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
class B extends A { use T { self::h insteadof U; } } => [Fatal error: Cannot use "self" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255
class B extends A { use T { parent::h as g; } } => [Fatal error: Cannot use "parent" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255
class B { use T { STATIC::h insteadof U; } } => [Fatal error: Cannot use "static" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255
class B { use T { f as g; Self::h as k; } } => [Fatal error: Cannot use "Self" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255
class B { use T { self::h insteadof U; } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
trait T { function h() { return 1; } } class B { use T { T::h as g; } } echo (new B)->g(), "\n"; => [1] 0
