--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A __debugInfo() that answers no array
--FILE--
<?php
$cases = [
    'class C { public $x = 1; function __debugInfo() { return null; } } var_dump(new C); print_r(new C); echo "\n";',
    'class C { public $x = 1; function __debugInfo() { return ["d" => 2]; } } var_dump(new C);',
    'class C { function __debugInfo() { return "s"; } } register_shutdown_function(function () { echo "shutdown\n"; }); var_dump(new C); echo "not reached\n";',
    'class C { function __debugInfo() { return 1.5; } } print_r(new C); echo "not reached\n";',
    'class C { public $v; function __debugInfo() { return $this->v; } } $c = new C; $c->v = new stdClass; var_dump($c);',
];
$dir = sys_get_temp_dir() . '/phl-debuginfo-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== '' && $l[0] !== '#'));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class C { public $x = 1; function __debugInfo() { return null; } } var_dump(new C); print_r(new C); echo "\n"; => [Deprecated: Returning null from C::__debugInfo() is deprecated, return an empty array instead @2|object(C)#1 (0) {|}|Deprecated: Returning null from C::__debugInfo() is deprecated, return an empty array instead @2|C Object|(|)] 0
class C { public $x = 1; function __debugInfo() { return ["d" => 2]; } } var_dump(new C); => [object(C)#1 (1) {|  ["d"]=>|  int(2)|}] 0
class C { function __debugInfo() { return "s"; } } register_shutdown_function(function () { echo "shutdown\n"; }); var_dump(new C); echo "not reached\n"; => [Fatal error: __debuginfo() must return an array @2|Stack trace:|shutdown] 255
class C { function __debugInfo() { return 1.5; } } print_r(new C); echo "not reached\n"; => [Fatal error: __debuginfo() must return an array @2|Stack trace:] 255
class C { public $v; function __debugInfo() { return $this->v; } } $c = new C; $c->v = new stdClass; var_dump($c); => [Fatal error: __debuginfo() must return an array @2|Stack trace:] 255
