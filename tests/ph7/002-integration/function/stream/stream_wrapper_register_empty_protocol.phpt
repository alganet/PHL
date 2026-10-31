--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty protocol registers, is listed and unregisters
--FILE--
<?php
/* php registers an EMPTY protocol: it is listed by stream_get_wrappers() and
 * can be unregistered once, though no url ever reaches it -- a scheme needs
 * two characters to be recognised. This is the first registration of the
 * run, so no earlier wrapper's slot is involved. */
set_error_handler(function ($n, $s) { if (error_reporting() & $n) echo "  ERR[$n] $s\n"; return true; });
class E { public $context; function stream_open($p, $m, $o, &$op) { echo "[open $p]"; return true; } }
var_dump(stream_wrapper_register('', 'E'));
var_dump(in_array('', stream_get_wrappers(), true));
var_dump(stream_wrapper_register('', 'E'));
var_dump(@fopen('://x', 'r'));
var_dump(stream_wrapper_unregister(''));
var_dump(in_array('', stream_get_wrappers(), true));
var_dump(stream_wrapper_unregister(''));
var_dump(stream_wrapper_register('', 'E'));
var_dump(in_array('', stream_get_wrappers(), true));
echo "done\n";
--EXPECT--
bool(true)
bool(true)
  ERR[2] stream_wrapper_register(): Protocol :// is already defined.
bool(false)
bool(false)
bool(true)
bool(false)
  ERR[2] stream_wrapper_unregister(): Unable to unregister protocol ://
bool(false)
bool(true)
bool(true)
done
