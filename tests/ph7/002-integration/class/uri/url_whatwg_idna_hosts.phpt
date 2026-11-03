--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\WhatWg\Url maps international hosts through IDNA, both ways
--FILE--
<?php
use Uri\WhatWg\Url;

foreach (["\u{c9}XAMPLE.com", 'xn--nxasmq6b.COM', "b\u{fc}cher.de", "\u{3b2}\u{3cc}\u{3bb}\u{3bf}\u{3c2}.gr",
          "fa\u{df}.de", "\u{fb00}.com", "a\u{3002}b\u{ff0e}c", "\u{2135}.com", "\u{1d11e}.test",
          "e\u{301}.com", "a\u{f73}\u{f73}.x", "\u{221e}", "a.xn--.b", "\u{200c}x"] as $host) {
    $u = Url::parse("https://$host/");
    echo json_encode($host), " => ", $u ? $u->getAsciiHost() . " | " . $u->getUnicodeHost() : "NULL", "\n";
}
foreach (['xn--a.com', 'xn--', "\u{fffd}.com", "a\u{e0001}.com"] as $host) {
    echo json_encode($host), " => ", var_export(Url::parse("https://$host/"), true), "\n";
}
--EXPECT--
"\u00c9XAMPLE.com" => xn--xample-9ua.com | éxample.com
"xn--nxasmq6b.COM" => xn--nxasmq6b.com | βόλοσ.com
"b\u00fccher.de" => xn--bcher-kva.de | bücher.de
"\u03b2\u03cc\u03bb\u03bf\u03c2.gr" => xn--nxasmm1c.gr | βόλος.gr
"fa\u00df.de" => xn--fa-hia.de | faß.de
"\ufb00.com" => ff.com | ff.com
"a\u3002b\uff0ec" => a.b.c | a.b.c
"\u2135.com" => xn--4db.com | א.com
"\ud834\udd1e.test" => xn--md1h.test | 𝄞.test
"e\u0301.com" => xn--9ca.com | é.com
"a\u0f73\u0f73.x" => xn--a-vigaea.x | aཱཱིི.x
"\u221e" => xn--59g | ∞
"a.xn--.b" => a..b | a..b
"\u200cx" => xn--x-rgn | ‌x
"xn--a.com" => NULL
"xn--" => NULL
"\ufffd.com" => NULL
"a\udb40\udc01.com" => NULL
