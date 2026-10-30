--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A dynamic class constant fetch in a default or a constant expression is read whole
--FILE--
<?php
$cases = [
    'class C { const A = 5; public $p = C::{"A"}; } echo (new C)->p, "\n";',
    'class C { const A = 5; } function f($a = C::{"A"}) { return $a; } echo f(), "\n";',
    'class C { const A = 5; public function __construct(public $p = self::{"A"}) {} } echo (new C)->p, "\n";',
    'class C { const A = 5; public function __construct(public $p = self::{"A"} { get => $this->p * 2; }) {} } echo (new C)->p, "\n";',
    'class C { const A = 1; public int $p = self::{"A"} { get => $this->p + 1; } } echo (new C)->p, "\n";',
    'class C { const A = 1; const B = [self::{"A"}, 2]; } echo json_encode(C::B), "\n";',
    'class C { public $p = C::{"A"} { get => 2; } }',
    'function f($a = C::{"A"}($x)) {}',
    'const X = C::{"A"} . f();',
    'const X = C::{"A"}::class;',
];
$dir = sys_get_temp_dir() . '/phl-dynconstdefault-' . getmypid();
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
class C { const A = 5; public $p = C::{"A"}; } echo (new C)->p, "\n"; => [5] 0
class C { const A = 5; } function f($a = C::{"A"}) { return $a; } echo f(), "\n"; => [5] 0
class C { const A = 5; public function __construct(public $p = self::{"A"}) {} } echo (new C)->p, "\n"; => [5] 0
class C { const A = 5; public function __construct(public $p = self::{"A"} { get => $this->p * 2; }) {} } echo (new C)->p, "\n"; => [10] 0
class C { const A = 1; public int $p = self::{"A"} { get => $this->p + 1; } } echo (new C)->p, "\n"; => [2] 0
class C { const A = 1; const B = [self::{"A"}, 2]; } echo json_encode(C::B), "\n"; => [[1,2]] 0
class C { public $p = C::{"A"} { get => 2; } } => [Fatal error: Cannot specify default value for virtual hooked property C::$p @2|Stack trace:|#0 {main}] 255
function f($a = C::{"A"}($x)) {} => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
const X = C::{"A"} . f(); => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
const X = C::{"A"}::class; => [Fatal error: (expression)::class cannot be used in constant expressions @2|Stack trace:|#0 {main}] 255
