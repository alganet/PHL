--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_decode substitutes each invalid UTF-8 byte
--FILE--
<?php
// json_decode() with JSON_INVALID_UTF8_SUBSTITUTE stands in one U+FFFD for
// every byte that is not part of a valid UTF-8 sequence -- a truncated or
// overlong sequence is as many replacements as it has bytes -- where
// json_encode() collapses each bad sequence into one. JSON_INVALID_UTF8_IGNORE
// drops the same bytes either way.
foreach (["a\xb0b", "a\xd0\xf2b", "a\xf0\x80\x80A", "\xc1\xc1", "\xe2\x82", "\xe2\x82x",
          "\xf0\x9f\x98", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xc0\xaf", "ok\xc3\xa9"] as $s) {
    $doc = '"' . $s . '"';
    echo str_pad(bin2hex($s), 12),
        ' decode ', bin2hex(json_decode($doc, false, 512, JSON_INVALID_UTF8_SUBSTITUTE)),
        ' ignore ', bin2hex(json_decode($doc, false, 512, JSON_INVALID_UTF8_IGNORE)),
        ' encode ', json_encode($s, JSON_INVALID_UTF8_SUBSTITUTE), "\n";
}
--EXPECT--
61b062       decode 61efbfbd62 ignore 6162 encode "a\ufffdb"
61d0f262     decode 61efbfbdefbfbd62 ignore 6162 encode "a\ufffd\ufffdb"
61f0808041   decode 61efbfbdefbfbdefbfbd41 ignore 6141 encode "a\ufffdA"
c1c1         decode efbfbdefbfbd ignore  encode "\ufffd\ufffd"
e282         decode efbfbdefbfbd ignore  encode "\ufffd"
e28278       decode efbfbdefbfbd78 ignore 78 encode "\ufffdx"
f09f98       decode efbfbdefbfbdefbfbd ignore  encode "\ufffd"
eda080       decode efbfbdefbfbdefbfbd ignore  encode "\ufffd"
f4908080     decode efbfbdefbfbdefbfbdefbfbd ignore  encode "\ufffd"
c0af         decode efbfbdefbfbd ignore  encode "\ufffd\ufffd"
6f6bc3a9     decode 6f6bc3a9 ignore 6f6bc3a9 encode "ok\u00e9"
