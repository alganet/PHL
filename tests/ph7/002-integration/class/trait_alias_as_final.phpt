--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait alias rule written final makes the method final
--FILE--
<?php
$cases = [
    'trait T1 { function foo() {} } class C1 { use T1 { T1::foo as final; } } class C2 extends C1 { public function foo() {} }',
    'trait T1 { function foo() {} } class C1 { use T1 { foo as final bar; } } class C2 extends C1 { public function bar() {} }',
    'trait T1 { function foo() { return 1; } } class C1 { use T1 { foo as final; } } echo (new C1)->foo(), (new ReflectionMethod("C1", "foo"))->isFinal() ? " final" : "", method_exists("C1", "final") ? " misnamed" : "", "\n";',
    'trait T1 { function foo() {} } class C1 { use T1 { foo as final bar; } } class C2 extends C1 { public function foo() {} } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-asfinal-' . getmypid();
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
trait T1 { function foo() {} } class C1 { use T1 { T1::foo as final; } } class C2 extends C1 { public function foo() {} } => [Fatal error: Cannot override final method C1::foo() @2|Stack trace:|#0 {main}] 255
trait T1 { function foo() {} } class C1 { use T1 { foo as final bar; } } class C2 extends C1 { public function bar() {} } => [Fatal error: Cannot override final method C1::bar() @2|Stack trace:|#0 {main}] 255
trait T1 { function foo() { return 1; } } class C1 { use T1 { foo as final; } } echo (new C1)->foo(), (new ReflectionMethod("C1", "foo"))->isFinal() ? " final" : "", method_exists("C1", "final") ? " misnamed" : "", "\n"; => [1 final] 0
trait T1 { function foo() {} } class C1 { use T1 { foo as final bar; } } class C2 extends C1 { public function foo() {} } echo "ran\n"; => [ran] 0
