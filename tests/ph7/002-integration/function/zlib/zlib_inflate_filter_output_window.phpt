--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
zlib.inflate reaches back as far as its 32 KiB output buffer, as php's filter does, so a window smaller than the data was compressed with still inflates it
--EXTENSIONS--
zlib
--FILE--
<?php
mt_srand(7);
$chunk = '';
for ($i = 0; $i < 20000; $i++) $chunk .= chr(mt_rand(0, 255));
$plain = $chunk . $chunk;                   // the second copy reaches 20000 bytes back
$gz = gzencode($plain, 9);                  // a 15-bit window
$f = fopen('php://memory', 'w+b');
fwrite($f, $gz);
rewind($f);
stream_filter_append($f, 'zlib.inflate', STREAM_FILTER_READ, ['window' => 16 + 14]);
$out = stream_get_contents($f);
var_dump(strlen($out), $out === $plain);
?>
--EXPECT--
int(40000)
bool(true)
