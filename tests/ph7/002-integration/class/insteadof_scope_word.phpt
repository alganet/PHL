--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A scope word in an insteadof list is the reserved trait name fatal
--FILE--
<?php
$cases = [
    'class B { use T { T::h insteadof self; } }',
    'class B { use T { T::h insteadof STATIC; } }',
    'class B { use T { T::h insteadof U, parent; } }',
    'class B { use T { T::h insteadof fn; } }',
    'trait T { function h() { return 1; } } trait U { function h() { return 2; } } class B { use T, U { T::h insteadof U; } } echo (new B)->h(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-insteadofscope-' . getmypid();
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
class B { use T { T::h insteadof self; } } => [Fatal error: Cannot use "self" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255
class B { use T { T::h insteadof STATIC; } } => [Fatal error: Cannot use "static" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255
class B { use T { T::h insteadof U, parent; } } => [Fatal error: Cannot use "parent" as trait name, as it is reserved @2|Stack trace:|#0 {main}] 255
class B { use T { T::h insteadof fn; } } => [Parse error: syntax error, unexpected token "fn" @2] 255
trait T { function h() { return 1; } } trait U { function h() { return 2; } } class B { use T, U { T::h insteadof U; } } echo (new B)->h(), "\n"; => [1] 0
