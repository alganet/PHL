--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait rule must name a trait the class uses
--FILE--
<?php
$cases = [
    'trait T1 { function foo() {} } trait T2 { function foo() {} } class C { use T1 { T2::foo insteadof T1; } }',
    'trait T1 { function foo() {} } trait T2 { function foo() {} } class C { use T1 { T1::foo insteadof T2; } }',
    'trait T {} class C { use T { WrongClass::method as m; } }',
    'class P { function m() {} } trait T { function m() {} } class C { use T { T::m insteadof P; } }',
    'interface I {} trait T { function m() {} } class C { use T { I::m as x; } }',
    'namespace N; trait T { function m() {} } class C { use T { X::m as x; } }',
    'trait T1 { function foo() {} } trait T2 { function foo() {} } class C { use T1 { T2::foo insteadof T1; } } $x = ;',
    'trait T1 { function foo() { return 1; } } trait T2 { function foo() { return 2; } } class C { use T1, T2 { T2::foo insteadof T1; T1::foo as one; } } $c = new C; echo $c->foo(), $c->one(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-traitref-' . getmypid();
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
trait T1 { function foo() {} } trait T2 { function foo() {} } class C { use T1 { T2::foo insteadof T1; } } => [Fatal error: Required Trait T2 wasn't added to C @2|Stack trace:|#0 {main}] 255
trait T1 { function foo() {} } trait T2 { function foo() {} } class C { use T1 { T1::foo insteadof T2; } } => [Fatal error: Required Trait T2 wasn't added to C @2|Stack trace:|#0 {main}] 255
trait T {} class C { use T { WrongClass::method as m; } } => [Fatal error: Could not find trait WrongClass @2|Stack trace:|#0 {main}] 255
class P { function m() {} } trait T { function m() {} } class C { use T { T::m insteadof P; } } => [Fatal error: Class P is not a trait, Only traits may be used in 'as' and 'insteadof' statements @2|Stack trace:|#0 {main}] 255
interface I {} trait T { function m() {} } class C { use T { I::m as x; } } => [Fatal error: Class I is not a trait, Only traits may be used in 'as' and 'insteadof' statements @2|Stack trace:|#0 {main}] 255
namespace N; trait T { function m() {} } class C { use T { X::m as x; } } => [Fatal error: Could not find trait N\X @2|Stack trace:|#0 {main}] 255
trait T1 { function foo() {} } trait T2 { function foo() {} } class C { use T1 { T2::foo insteadof T1; } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
trait T1 { function foo() { return 1; } } trait T2 { function foo() { return 2; } } class C { use T1, T2 { T2::foo insteadof T1; T1::foo as one; } } $c = new C; echo $c->foo(), $c->one(), "\n"; => [21] 0
