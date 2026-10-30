--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A readonly hooked property is held while its hook list is read
--FILE--
<?php
$cases = [
    'class A { public readonly int $r { public get; } }',
    'class A { public readonly int $r { get; } }',
    'class A { public readonly int $r { get => 1; } }',
    'class A { public readonly int $r { get => 1; } } $x = ;',
    'abstract class A { public readonly int $r { public static ? A $s',
    'class A { function __construct(public readonly int $r { public get; }) {} }',
    'class A { public readonly int $r; function __construct() { $this->r = 3; } } echo (new A)->r, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-rohook-' . getmypid();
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
class A { public readonly int $r { public get; } } => [Fatal error: Cannot use the public modifier on a property hook @2] 255
class A { public readonly int $r { get; } } => [Fatal error: Hooked properties cannot be readonly @2|Stack trace:|#0 {main}] 255
class A { public readonly int $r { get => 1; } } => [Fatal error: Hooked properties cannot be readonly @2|Stack trace:|#0 {main}] 255
class A { public readonly int $r { get => 1; } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
abstract class A { public readonly int $r { public static ? A $s => [Fatal error: Cannot use the public modifier on a property hook @2] 255
class A { function __construct(public readonly int $r { public get; }) {} } => [Fatal error: Cannot use the public modifier on a property hook @2] 255
class A { public readonly int $r; function __construct() { $this->r = 3; } } echo (new A)->r, "\n"; => [3] 0
