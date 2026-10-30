--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Attribute groups before a readonly anonymous class
--FILE--
<?php
$cases = [
    '$o = new #[A] readonly class { public int $f = 1; }; echo $o->f, "\n";',
    '$o = new #[A] #[B] readonly class (1) { function __construct($x) { echo $x, "\n"; } };',
    '$o = new #[A] #[AllowDynamicProperties] readonly class {}; foreach ((new ReflectionClass($o))->getAttributes() as $a) echo $a->getName(), "\n";',
    '$o = new #[A] readonly class {}; foreach ((new ReflectionClass($o))->getAttributes() as $a) echo $a->getName(), "\n";',
    '$o = new readonly #[A] class {};',
    '$o = new #[A] readonly X;',
    '$o = new #[A] readonly;',
];
$dir = sys_get_temp_dir() . '/phl-anonro-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
$o = new #[A] readonly class { public int $f = 1; }; echo $o->f, "\n"; => [Fatal error: Readonly property class@anonymous::$f cannot have default value @2|Stack trace:|#0 {main}] 255
$o = new #[A] #[B] readonly class (1) { function __construct($x) { echo $x, "\n"; } }; => [1] 0
$o = new #[A] #[AllowDynamicProperties] readonly class {}; foreach ((new ReflectionClass($o))->getAttributes() as $a) echo $a->getName(), "\n"; => [Fatal error: Cannot apply #[\AllowDynamicProperties] to readonly class class@anonymous @2|Stack trace:|#0 {main}] 255
$o = new #[A] readonly class {}; foreach ((new ReflectionClass($o))->getAttributes() as $a) echo $a->getName(), "\n"; => [A] 0
$o = new readonly #[A] class {}; => [Parse error: syntax error, unexpected token "#[", expecting "class" @2] 255
$o = new #[A] readonly X; => [Parse error: syntax error, unexpected identifier "X", expecting "class" @2] 255
$o = new #[A] readonly; => [Parse error: syntax error, unexpected token ";", expecting "class" @2] 255
