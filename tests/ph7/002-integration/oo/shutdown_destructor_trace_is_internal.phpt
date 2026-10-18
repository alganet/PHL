--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructor the end-of-script pass runs shows no call site in its trace
--FILE--
<?php
declare(strict_types=1);
// A destructor the end-of-script pass runs has no PHP frame under it: php shows its
// frame with no file or line, as it does a shutdown function's, while one released
// by a statement keeps that statement's call site.
function takes_int(int $x) { return $x; }
class D {
    function __construct(public string $n) {}
    function __destruct() {
        echo "{$this->n}:\n";
        foreach (debug_backtrace() as $f) {
            echo "  ", isset($f['file']) ? 'F:' . $f['line'] : '[internal function]', ' ', $f['class'] ?? '', $f['type'] ?? '', $f['function'], "\n";
        }
        try { takes_int("5"); } catch (TypeError $e) { echo "  still strict: ", str_replace(__FILE__, 'F', $e->getMessage()), "\n"; }
    }
}
$kept = new D('left for the end');
function f() { $l = new D('a local'); }
f();
$dropped = new D('dropped');
$dropped = null;
// a throw from such a destructor is reported with that same frame
$f = sys_get_temp_dir() . '/phl_sdt_' . getmypid() . '.php';
file_put_contents($f, '<?php class T { function __destruct() { throw new Exception("t"); } } $t = new T;');
exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 -d html_errors=0 ' . escapeshellarg($f) . ' 2>&1', $lines);
unlink($f);
echo implode("\n", array_filter($lines, fn($l) => str_starts_with($l, '#'))), "\n";
echo "end\n";
--EXPECT--
a local:
  F:19 D->__destruct
  still strict: takes_int(): Argument #1 ($x) must be of type int, string given, called in F on line 14
dropped:
  F:21 D->__destruct
  still strict: takes_int(): Argument #1 ($x) must be of type int, string given, called in F on line 14
#0 [internal function]: T->__destruct()
#1 {main}
end
left for the end:
  [internal function] D->__destruct
  still strict: takes_int(): Argument #1 ($x) must be of type int, string given, called in F on line 14
