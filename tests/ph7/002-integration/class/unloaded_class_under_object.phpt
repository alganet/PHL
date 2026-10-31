--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class nothing has loaded is not taken for a subtype of object
--FILE--
<?php
$cases = [
    'class P { function c(): object {} } class T extends P { function c(): Unknown {} } echo "not reached\n";',
    'class P { function c(): object {} } class T extends P { function c(): ?Unknown {} } echo "not reached\n";',
    'interface I { function c(): object; } class T implements I { function c(): Unknown {} } echo "not reached\n";',
    'class T extends SplObjectStorage { function current(): Unknown {} } echo "not reached\n";',
    'class T implements IteratorAggregate { function getIterator(): Unknown {} } echo "not reached\n";',
    'class P { function c(): object {} } class T extends P { function c(): Later {} } class Later {} echo "later class: compiled\n";',
    'spl_autoload_register(function ($c) { eval("class $c {}"); }); class T extends SplObjectStorage { function current(): Auto {} } echo "autoloaded: compiled\n";',
    'class P { function c(): object {} } class T extends P { function c(): T { return $this; } } echo "itself: compiled\n";',
    'class P { function c(object $o) {} } class T extends P { function c(Unknown $o) {} } echo "not reached\n";',
];
$dir = sys_get_temp_dir() . '/phl-objunres-' . getmypid();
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
class P { function c(): object {} } class T extends P { function c(): Unknown {} } echo "not reached\n"; => [Fatal error: Could not check compatibility between T::c(): Unknown and P::c(): object, because class Unknown is not available @2|Stack trace:|#0 {main}] 255
class P { function c(): object {} } class T extends P { function c(): ?Unknown {} } echo "not reached\n"; => [Fatal error: Declaration of T::c(): ?Unknown must be compatible with P::c(): object @2|Stack trace:|#0 {main}] 255
interface I { function c(): object; } class T implements I { function c(): Unknown {} } echo "not reached\n"; => [Fatal error: Could not check compatibility between T::c(): Unknown and I::c(): object, because class Unknown is not available @2|Stack trace:|#0 {main}] 255
class T extends SplObjectStorage { function current(): Unknown {} } echo "not reached\n"; => [Fatal error: Could not check compatibility between T::current(): Unknown and SplObjectStorage::current(): object, because class Unknown is not available @2|Stack trace:|#0 {main}] 255
class T implements IteratorAggregate { function getIterator(): Unknown {} } echo "not reached\n"; => [Fatal error: Could not check compatibility between T::getIterator(): Unknown and IteratorAggregate::getIterator(): Traversable, because class Unknown is not available @2|Stack trace:|#0 {main}] 255
class P { function c(): object {} } class T extends P { function c(): Later {} } class Later {} echo "later class: compiled\n"; => [later class: compiled] 0
spl_autoload_register(function ($c) { eval("class $c {}"); }); class T extends SplObjectStorage { function current(): Auto {} } echo "autoloaded: compiled\n"; => [autoloaded: compiled] 0
class P { function c(): object {} } class T extends P { function c(): T { return $this; } } echo "itself: compiled\n"; => [itself: compiled] 0
class P { function c(object $o) {} } class T extends P { function c(Unknown $o) {} } echo "not reached\n"; => [Fatal error: Declaration of T::c(Unknown $o) must be compatible with P::c(object $o) @2|Stack trace:|#0 {main}] 255
