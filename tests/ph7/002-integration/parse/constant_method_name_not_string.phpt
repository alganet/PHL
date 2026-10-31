--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method name written as a constant that is not a string is a compile error
--FILE--
<?php
$cases = [
    'echo "not reached\n"; $o = new stdClass; $o->{0}();',
    'class C { static function m() {} } echo "not reached\n"; C::{true}();',
    'echo "not reached\n"; $o = new stdClass; $o?->{null}();',
    'echo "not reached\n"; $o = new stdClass; $o->{1 + 1}();',
    'echo "not reached\n"; $o = new stdClass; $o->{(1)}();',
    'echo "not reached\n"; $o = new stdClass; $o->{[1]}();',
    'echo "not reached\n"; $o = new stdClass; $o->{PHP_INT_MAX}();',
    'echo "runs\n"; $o = new stdClass; try { $o->{(int) "5"}(); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'echo "runs\n"; $o = new stdClass; $n = 0; try { $o->{$n}(); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'class D { function ab() { return "ab\n"; } } echo (new D)->{"a" . "b"}();',
    'echo "runs\n"; $o = new stdClass; $o->{0} = 1; var_dump($o->{0});',
];
$dir = sys_get_temp_dir() . '/phl-methname-' . getmypid();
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
echo "not reached\n"; $o = new stdClass; $o->{0}(); => [Fatal error: Method name must be a string @2|Stack trace:|#0 {main}] 255
class C { static function m() {} } echo "not reached\n"; C::{true}(); => [Fatal error: Method name must be a string @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; $o = new stdClass; $o?->{null}(); => [Fatal error: Method name must be a string @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; $o = new stdClass; $o->{1 + 1}(); => [Fatal error: Method name must be a string @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; $o = new stdClass; $o->{(1)}(); => [Fatal error: Method name must be a string @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; $o = new stdClass; $o->{[1]}(); => [Fatal error: Method name must be a string @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; $o = new stdClass; $o->{PHP_INT_MAX}(); => [Fatal error: Method name must be a string @2|Stack trace:|#0 {main}] 255
echo "runs\n"; $o = new stdClass; try { $o->{(int) "5"}(); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [runs|Method name must be a string] 0
echo "runs\n"; $o = new stdClass; $n = 0; try { $o->{$n}(); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [runs|Method name must be a string] 0
class D { function ab() { return "ab\n"; } } echo (new D)->{"a" . "b"}(); => [ab] 0
echo "runs\n"; $o = new stdClass; $o->{0} = 1; var_dump($o->{0}); => [runs|int(1)] 0
