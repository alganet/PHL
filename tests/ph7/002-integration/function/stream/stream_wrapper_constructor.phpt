--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper's constructor runs on every instance php makes
--FILE--
<?php
/* php runs a userland wrapper's constructor, with no arguments, on every
 * instance it makes -- one per operation -- once `$context` is set, and
 * whatever its visibility. A constructor that throws (a required parameter is
 * the ArgumentCountError) ends the operation with that exception alone. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class W {
  public $context; public static $n = 0; public $id;
  function __construct() { $this->id = ++self::$n; echo "[new #{$this->id} context=", gettype($this->context), " args=", func_num_args(), "]"; }
  function stream_open($p, $m, $o, &$op) { echo "[open #{$this->id}]"; return true; }
  function stream_read($n) { return ''; }
  function stream_eof() { return true; }
  function stream_stat() { echo "[stat #{$this->id}]"; return ['mode' => 0100644]; }
  function url_stat($p, $f) { echo "[url_stat #{$this->id}]"; return ['mode' => 0100644, 'size' => 3]; }
  function dir_opendir($p, $o) { echo "[opendir #{$this->id}]"; return true; }
  function dir_readdir() { return false; }
  function unlink($p) { echo "[unlink #{$this->id}]"; return true; }
}
class Throws { public $context; function __construct() { throw new Exception('constructor threw'); }
  function stream_open($p, $m, $o, &$op) { echo "[open]"; return true; } function url_stat($p, $f) { echo "[url_stat]"; return []; } }
class Priv { public $context; private function __construct() { echo "[private constructor]"; }
  function stream_open($p, $m, $o, &$op) { return true; } }
class Req { public $context; function __construct($x) {} function stream_open($p, $m, $o, &$op) { return true; } }
foreach (['ww' => 'W', 'thr' => 'Throws', 'prv' => 'Priv', 'req' => 'Req'] as $s => $c) stream_wrapper_register($s, $c);
echo "fopen: "; $f = fopen('ww://a', 'r'); echo "\n";
echo "fstat: "; fstat($f); echo "\n";
echo "file_exists: "; var_dump(file_exists('ww://b'));
echo "opendir: "; opendir('ww://c'); echo "\n";
echo "unlink: "; unlink('ww://d'); echo "\n";
echo "SplFileObject: "; new SplFileObject('ww://e'); echo "\n";
echo "with a context: "; fopen('ww://f', 'r', false, stream_context_create()); echo "\n";
foreach (['thr', 'req'] as $s) {
  foreach (['fopen' => fn() => fopen("$s://x", 'r'), 'file_exists' => fn() => file_exists("$s://y")] as $k => $fn) {
    echo "$s $k: ";
    try { var_dump($fn()); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n  ", explode("\n", $e->getTraceAsString())[0], "\n"; }
  }
}
echo "private: "; var_dump((bool)fopen('prv://x', 'r'));
echo "done\n";
--EXPECT--
fopen: [new #1 context=resource args=0][open #1]
fstat: [stat #1]
file_exists: [new #2 context=NULL args=0][url_stat #2]bool(true)
opendir: [new #3 context=resource args=0][opendir #3]
unlink: [new #4 context=resource args=0][unlink #4]
SplFileObject: [new #5 context=NULL args=0][url_stat #5][new #6 context=resource args=0][open #6]
with a context: [new #7 context=resource args=0][open #7]
thr fopen: Exception: constructor threw
  #0 [internal function]: Throws->__construct()
thr file_exists: Exception: constructor threw
  #0 [internal function]: Throws->__construct()
req fopen: ArgumentCountError: Too few arguments to function Req::__construct(), 0 passed and exactly 1 expected
  #0 [internal function]: Req->__construct()
req file_exists: ArgumentCountError: Too few arguments to function Req::__construct(), 0 passed and exactly 1 expected
  #0 [internal function]: Req->__construct()
private: [private constructor]bool(true)
done
