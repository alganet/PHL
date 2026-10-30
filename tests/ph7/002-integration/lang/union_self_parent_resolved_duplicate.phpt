--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A union naming the class twice through self, parent or static is php's duplicate-type fatal
--FILE--
<?php
$cases = [
    'class B { function m(): self|B {} }',
    'class B { function m(): B|SELF {} }',
    'namespace N; class B { function m(): self|\\N\\B {} }',
    'class A {} class B extends A { function m(): parent|A {} }',
    'class A {} class B extends A { function m(): parent|PARENT {} }',
    'class B { function m(): static|STATIC {} }',
    'class B { public self|B $p; }',
    'interface I { function m(): self|I; }',
    'trait T { function m(): self|SELF {} }',
    'trait T { function m(): self|T {} } echo "ran\n";',
    'class B { function m() { return function(): self|B {}; } } echo "ran\n";',
    'namespace N; use X\\Y as Z; function f(): Z|\\X\\Y {}',
];
$dir = sys_get_temp_dir() . '/phl-dupself-' . getmypid();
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
class B { function m(): self|B {} } => [Fatal error: Duplicate type B is redundant @2|Stack trace:|#0 {main}] 255
class B { function m(): B|SELF {} } => [Fatal error: Duplicate type B is redundant @2|Stack trace:|#0 {main}] 255
namespace N; class B { function m(): self|\N\B {} } => [Fatal error: Duplicate type N\B is redundant @2|Stack trace:|#0 {main}] 255
class A {} class B extends A { function m(): parent|A {} } => [Fatal error: Duplicate type A is redundant @2|Stack trace:|#0 {main}] 255
class A {} class B extends A { function m(): parent|PARENT {} } => [Fatal error: Duplicate type A is redundant @2|Stack trace:|#0 {main}] 255
class B { function m(): static|STATIC {} } => [Fatal error: Duplicate type static is redundant @2|Stack trace:|#0 {main}] 255
class B { public self|B $p; } => [Fatal error: Duplicate type B is redundant @2|Stack trace:|#0 {main}] 255
interface I { function m(): self|I; } => [Fatal error: Duplicate type I is redundant @2|Stack trace:|#0 {main}] 255
trait T { function m(): self|SELF {} } => [Fatal error: Duplicate type SELF is redundant @2|Stack trace:|#0 {main}] 255
trait T { function m(): self|T {} } echo "ran\n"; => [ran] 0
class B { function m() { return function(): self|B {}; } } echo "ran\n"; => [ran] 0
namespace N; use X\Y as Z; function f(): Z|\X\Y {} => [Fatal error: Duplicate type X\Y is redundant @2|Stack trace:|#0 {main}] 255
