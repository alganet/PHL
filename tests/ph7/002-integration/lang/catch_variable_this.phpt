--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch variable or a top-level static named $this is refused
--FILE--
<?php
$cases = [
    'try { } catch (Exception $this) { }',
    'class A { function f() { try { } catch (Exception $this) { } } }',
    'function g() { try { yield 1; } catch (Exception $this) { } }',
    'static $a, $this;',
    'try { } catch (Exception $this) { } $x = ;',
    'try { throw new Exception("x"); } catch (Exception $e) { echo $e->getMessage(), "\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-catchthis-' . getmypid();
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
try { } catch (Exception $this) { } => [Fatal error: Cannot re-assign $this @2|Stack trace:|#0 {main}] 255
class A { function f() { try { } catch (Exception $this) { } } } => [Fatal error: Cannot re-assign $this @2|Stack trace:|#0 {main}] 255
function g() { try { yield 1; } catch (Exception $this) { } } => [Fatal error: Cannot re-assign $this @2|Stack trace:|#0 {main}] 255
static $a, $this; => [Fatal error: Cannot use $this as static variable @2|Stack trace:|#0 {main}] 255
try { } catch (Exception $this) { } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
try { throw new Exception("x"); } catch (Exception $e) { echo $e->getMessage(), "\n"; } => [x] 0
