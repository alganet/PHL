--TEST--
dechunk decodes bucket by bucket as php's does, overflow guard included
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class tap extends php_user_filter {
    public static $seen = [];
    function filter($in, $out, &$consumed, $closing): int {
        while ($b = stream_bucket_make_writeable($in)) {
            self::$seen[] = $b->datalen;
            $consumed += $b->datalen;
            stream_bucket_append($out, $b);
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('tap', 'tap');

function dechunk(array $writes) {
    $s = fopen('php://memory', 'wb+');
    stream_filter_append($s, 'dechunk', STREAM_FILTER_WRITE);
    stream_filter_append($s, 'tap', STREAM_FILTER_WRITE);
    tap::$seen = [];
    foreach ($writes as $w) {
        fwrite($s, $w);
    }
    rewind($s);
    echo json_encode(stream_get_contents($s)), ' buckets ', json_encode(tap::$seen), "\n";
}
echo "-- body bytes leave as they arrive\n";
dechunk(["5\r\nhel", "lo\r\n0\r\n\r\n"]);
echo "-- a size line split across writes\n";
dechunk(["1", "0", "\r", "\n0123456789ABCDEF\r\n0\r\n"]);
echo "-- an extension, a bare LF, and a lone CR\n";
dechunk(["3;name=value\nabc\n2\rxy\r\n0\n"]);
echo "-- not chunked: everything passes through\n";
dechunk(["hello\r\n", "world"]);
dechunk(["3\r\nabcX\r\n2\r\nde\r\n"]);
echo "-- a size wider than size_t stops the parse\n";
dechunk([str_repeat("f", 40) . "\nBODY\n0\n"]);
--EXPECT--
-- body bytes leave as they arrive
"hello" buckets [3,2]
-- a size line split across writes
"0123456789ABCDEF" buckets [0,0,0,16]
-- an extension, a bare LF, and a lone CR
"abcxy\r\n0\n" buckets [9]
-- not chunked: everything passes through
"hello\r\nworld" buckets [7,5]
"abcX\r\n2\r\nde\r\n" buckets [13]
-- a size wider than size_t stops the parse
"ffffffffffffffffffffffff\nBODY\n0\n" buckets [32]
