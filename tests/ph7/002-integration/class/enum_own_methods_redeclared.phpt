--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum body may not declare cases(), a backed one from() or tryFrom(), nor __debugInfo
--FILE--
<?php
$cases = [
    "enum Foo {\n    case Bar;\n    public static function cases(): array { return []; }\n}",
    "enum Foo: int {\n    case Bar = 1;\n    public static function TryFrom(int|string \$v): ?static { return null; }\n}",
    "enum Foo {\n    case Bar;\n    public function __debugInfo(): array { return []; }\n}",
    'enum Foo { case Bar; public static function from() { return 1; } } echo Foo::from(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-enumown-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo json_encode($src), " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
"enum Foo {\n    case Bar;\n    public static function cases(): array { return []; }\n}" => [Fatal error: Cannot redeclare Foo::cases() @2|Stack trace:|#0 {main}] 255
"enum Foo: int {\n    case Bar = 1;\n    public static function TryFrom(int|string $v): ?static { return null; }\n}" => [Fatal error: Cannot redeclare Foo::tryfrom() @2|Stack trace:|#0 {main}] 255
"enum Foo {\n    case Bar;\n    public function __debugInfo(): array { return []; }\n}" => [Fatal error: Enum Foo cannot include magic method __debugInfo @2|Stack trace:|#0 {main}] 255
"enum Foo { case Bar; public static function from() { return 1; } } echo Foo::from(), \"\\n\";" => [1] 0
