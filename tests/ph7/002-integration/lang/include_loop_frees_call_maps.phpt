--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A chunk included or evaluated again and again frees its call sites' maps
--DESCRIPTION--
Each include of a file (and each eval of code) compiles its top level anew;
the argument maps its calls carry are freed with it, while the functions,
closures and classes it declares keep theirs -- called here after the include
that compiled them returned, and again by later includes.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl_incmap_' . getmypid();
@mkdir($dir);
file_put_contents("$dir/t.php", '<?php
$r[] = str_pad(string: "a", length: 3, pad_string: "-") . strlen("xy") . max(1, 2, 3);
$r[] = (new ArrayObject(array: [1, 2]))->count() . implode(",", array_map(fn($x) => $x * 2, [1, 2]));
$r[] = (new class(v: 5) { public function __construct(public int $v) {} })->v;
if (!function_exists("incmap_f")) { function incmap_f(int $a, int ...$b) { return $a + array_sum($b); } }
$r[] = incmap_f(1, 2, 3) . incmap_f(a: 4);
$g = function (string $s, int $n = 2) { return str_repeat($s, $n); };
if ($nest) { $nest = false; include __FILE__; }
return $g;
');
function run($dir, $n) {
    $r = [];
    for ($i = 0; $i < $n; $i++) {
        $nest = $i % 2 == 0;
        $g = include "$dir/t.php";
        $r[] = $g(s: 'z') . $g('y', n: 1) . eval('return sprintf("%02d", ' . $i . ') . strtoupper(string: "q") . (new SplStack())->count();');
    }
    return $r;
}
$out = run($dir, 3);
echo implode("\n", $out), "\n";
echo count(run($dir, 300)), "\n";
echo incmap_f(a: 1, b: 2), "\n";
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
a--23
22,4
5
64
a--23
22,4
5
64
zzy00Q0
a--23
22,4
5
64
zzy01Q0
a--23
22,4
5
64
a--23
22,4
5
64
zzy02Q0
2100
3
