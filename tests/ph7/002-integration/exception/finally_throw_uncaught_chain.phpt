--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw out of a finally that nothing catches still takes the exception in flight as its previous
--FILE--
<?php
$cases = [
    'function f() { try { throw new Exception("outer"); } finally { try { throw new Error("fin"); } catch (Exception $e) {} } } f();',
    'function f() { try { throw new Exception("outer"); } finally { try { new NotExists(); } catch (Exception $e) {} } } f();',
    'function f() { try { throw new Exception("outer"); } finally { try { new NotExists(); } finally { } } } f();',
    'function f() { try { throw new Exception("outer"); } finally { throw new Error("fin"); } } f();',
    '$f = new Fiber(function () { try { throw new Exception("outer"); } finally { try { throw new Error("fin"); } catch (TypeError $t) {} } }); try { $f->start(); } catch (Throwable $e) { echo $e->getMessage(), " prev=", $e->getPrevious()->getMessage(), "\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-finchain-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/', '/\S*phl-finchain-\d+[\\\\\/]t\.php/'], [' @$1', ' @$1', 't.php'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
function f() { try { throw new Exception("outer"); } finally { try { throw new Error("fin"); } catch (Exception $e) {} } } f(); => [Fatal error: Uncaught Exception: outer @2|Stack trace:|#0 t.php(2): f()|#1 {main}|Next Error: fin @2|Stack trace:|#0 t.php(2): f()|#1 {main}|  thrown @2] 255
function f() { try { throw new Exception("outer"); } finally { try { new NotExists(); } catch (Exception $e) {} } } f(); => [Fatal error: Uncaught Exception: outer @2|Stack trace:|#0 t.php(2): f()|#1 {main}|Next Error: Class "NotExists" not found @2|Stack trace:|#0 t.php(2): f()|#1 {main}|  thrown @2] 255
function f() { try { throw new Exception("outer"); } finally { try { new NotExists(); } finally { } } } f(); => [Fatal error: Uncaught Exception: outer @2|Stack trace:|#0 t.php(2): f()|#1 {main}|Next Error: Class "NotExists" not found @2|Stack trace:|#0 t.php(2): f()|#1 {main}|  thrown @2] 255
function f() { try { throw new Exception("outer"); } finally { throw new Error("fin"); } } f(); => [Fatal error: Uncaught Exception: outer @2|Stack trace:|#0 t.php(2): f()|#1 {main}|Next Error: fin @2|Stack trace:|#0 t.php(2): f()|#1 {main}|  thrown @2] 255
$f = new Fiber(function () { try { throw new Exception("outer"); } finally { try { throw new Error("fin"); } catch (TypeError $t) {} } }); try { $f->start(); } catch (Throwable $e) { echo $e->getMessage(), " prev=", $e->getPrevious()->getMessage(), "\n"; } => [fin prev=outer] 0
