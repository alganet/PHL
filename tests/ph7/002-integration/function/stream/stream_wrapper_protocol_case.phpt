--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland protocol is registered and found by its case as written
--FILE--
<?php
/* php keys its wrapper registry by the protocol AS WRITTEN: `WW` registers
 * beside `ww`, and only an exact spelling unregisters one. Opening a url looks
 * the scheme up as written first and lowercased only when nothing answers, so
 * `WW://` reaches the `WW` wrapper and `Ww://` the `ww` one -- and either way
 * the wrapper is handed the url the script wrote. */
set_error_handler(function ($n, $s) { if (error_reporting() & $n) echo "  ERR[$n] $s\n"; return true; });
class A { public $context; function stream_open($p, $m, $o, &$op) { echo "[A $p]"; return true; } }
class B { public $context; function stream_open($p, $m, $o, &$op) { echo "[B $p]"; return true; } }
var_dump(stream_wrapper_register('ww', 'A'));
var_dump(stream_wrapper_register('WW', 'B'));
var_dump(stream_wrapper_register('ww', 'B'));
var_dump(stream_wrapper_register('Mix.Ed', 'B'));
foreach (['ww://x', 'WW://x', 'Ww://x', 'wW://x', 'Mix.Ed://x', 'mix.ed://x', 'MIX.ED://x', 'PHP://memory'] as $u) {
  echo "$u: "; $f = @fopen($u, 'r'); echo $f ? " ok" : " fail", "\n";
}
var_dump(in_array('WW', stream_get_wrappers()), in_array('ww', stream_get_wrappers()));
var_dump(stream_wrapper_unregister('Ww'));
var_dump(stream_wrapper_unregister('WW'));
echo "WW://x after: "; $f = fopen('WW://x', 'r'); echo $f ? " ok" : " fail", "\n";
echo "done\n";
--EXPECT--
bool(true)
bool(true)
  ERR[2] stream_wrapper_register(): Protocol ww:// is already defined.
bool(false)
bool(true)
ww://x: [A ww://x] ok
WW://x: [B WW://x] ok
Ww://x: [A Ww://x] ok
wW://x: [A wW://x] ok
Mix.Ed://x: [B Mix.Ed://x] ok
mix.ed://x:  fail
MIX.ED://x:  fail
PHP://memory:  ok
bool(true)
bool(true)
  ERR[2] stream_wrapper_unregister(): Unable to unregister protocol Ww://
bool(false)
bool(true)
WW://x after: [A WW://x] ok
done
