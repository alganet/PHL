--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A gb18030 four-byte sequence the input cuts short decodes to one U+FFFD
--FILE--
<?php
foreach (["\x90\x30", "\x90\x30\x81", "\x90", "\x90\x30A", "\x81\x30\xFF"] as $tail) {
  foreach ([0, 4095 - 47] as $pad) {
    $d = Dom\HTMLDocument::createFromString('<meta charset="gb18030"><body>' . str_repeat('A', $pad) . 'X' . $tail, LIBXML_NOERROR);
    $t = $d->body->textContent;
    echo bin2hex($tail), " pad=$pad => ", bin2hex(substr($t, $pad)), "\n";
  }
}
foreach (["\x90\x30", "\x90\x30\x81", "\x90\x30A", "\x90\x30\x81A", "\x90", "\x90\x30\x81\x30", "\x81\x30\xFF\x30", "\x90\x30\x81\x30B"] as $tail) {
  $d = Dom\HTMLDocument::createFromString('<meta charset="gb18030"><p>X' . $tail . '</p>', LIBXML_NOERROR);
  echo bin2hex($tail), " => ", bin2hex($d->querySelector('p')->textContent), "\n";
}
--EXPECT--
9030 pad=0 => 58efbfbd
9030 pad=4048 => 58efbfbd
903081 pad=0 => 58efbfbd
903081 pad=4048 => 58efbfbd
90 pad=0 => 58efbfbd
90 pad=4048 => 58efbfbd
903041 pad=0 => 58efbfbd3041
903041 pad=4048 => 58efbfbd3041
8130ff pad=0 => 58efbfbd30efbfbd
8130ff pad=4048 => 58efbfbd30efbfbd
9030 => 58efbfbd30
903081 => 58efbfbd30efbfbd
903041 => 58efbfbd3041
90308141 => 58efbfbd30e4b884
90 => 58efbfbd
90308130 => 58f0908080
8130ff30 => 58efbfbd30efbfbd30
9030813042 => 58f090808042
