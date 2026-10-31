--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Forty userland protocols register and open
--FILE--
<?php
/* php sets no limit on how many protocols a script registers. PHL keeps a
 * fixed pool of wrapper slots; it held 8, and the ninth registration failed
 * with a warning php never gives. Forty wrappers, each opened through. */
class W { public $context; public static $seen = 0; function stream_open($p, $m, $o, &$op) { self::$seen++; return true; } }
$ok = 0;
for ($i = 0; $i < 40; $i++) { $ok += stream_wrapper_register("w$i", 'W') ? 1 : 0; }
var_dump($ok);
for ($i = 0; $i < 40; $i++) { fclose(fopen("w$i://x", 'r')); }
var_dump(W::$seen);
var_dump(count(array_filter(stream_get_wrappers(), fn($w) => preg_match('/^w\d+$/', $w))));
for ($i = 0; $i < 40; $i += 2) { stream_wrapper_unregister("w$i"); }
for ($i = 0; $i < 10; $i++) { $ok += stream_wrapper_register("again$i", 'W') ? 1 : 0; }
var_dump($ok);
echo "done\n";
--EXPECT--
int(40)
int(40)
int(40)
int(50)
done
