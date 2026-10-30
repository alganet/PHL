--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
NoDiscard is refused on the magic methods whose return php never uses
--FILE--
<?php
$cases = [
    'class C { #[\\NoDiscard] public function __clone() {} }',
    'class C { #[\\NoDiscard] public function __set($a, $b) {} }',
    'class C { #[\\NoDiscard] public function __wakeup() {} }',
    'class C { #[\\NoDiscard] public function __clone() {} } $x = ;',
    'class C { #[\\NoDiscard] public function __get($a) { return 1; } } $c = new C; echo $c->x, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-nodiscard-' . getmypid();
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
class C { #[\NoDiscard] public function __clone() {} } => [Fatal error: Method C::__clone cannot be #[\NoDiscard] @2|Stack trace:|#0 {main}] 255
class C { #[\NoDiscard] public function __set($a, $b) {} } => [Fatal error: Method C::__set cannot be #[\NoDiscard] @2|Stack trace:|#0 {main}] 255
class C { #[\NoDiscard] public function __wakeup() {} } => [Fatal error: Method C::__wakeup cannot be #[\NoDiscard] @2|Stack trace:|#0 {main}] 255
class C { #[\NoDiscard] public function __clone() {} } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class C { #[\NoDiscard] public function __get($a) { return 1; } } $c = new C; echo $c->x, "\n"; => [1] 0
