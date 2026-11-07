--TEST--
A cloned StreamBucket names the same bucket, and outliving the clone keeps it linked
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class f extends php_user_filter {
    public static $mode = 0;
    function filter($in, $out, &$consumed, $closing): int {
        while ($b = stream_bucket_make_writeable($in)) {
            $consumed += $b->datalen;
            switch (self::$mode) {
                case 0: stream_bucket_prepend($out, $b); stream_bucket_prepend($out, $b); break;
                case 1: stream_bucket_prepend($out, $b); stream_bucket_prepend($out, clone $b); break;
                case 2: $c = clone $b; stream_bucket_append($out, $c); stream_bucket_append($out, $b); break;
                case 3: stream_bucket_prepend($out, clone $b); stream_bucket_prepend($out, $b); break;
                case 4:
                    $b->data = strtoupper($b->data);
                    stream_bucket_prepend($out, $b);
                    stream_bucket_prepend($out, clone $b);
                    stream_bucket_prepend($out, $b);
                    break;
                case 5:
                    (function () use ($b) { $tmp = clone $b; })();
                    var_dump(is_resource($b->bucket));
                    stream_bucket_append($out, $b);
                    break;
            }
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('f', 'f');
for ($m = 0; $m < 6; $m++) {
    f::$mode = $m;
    $s = fopen('php://memory', 'wb+');
    stream_filter_append($s, 'f', STREAM_FILTER_WRITE);
    fwrite($s, "ab");
    rewind($s);
    echo $m, ' ', json_encode(stream_get_contents($s)), "\n";
}
--EXPECT--
0 "ab"
1 "ab"
2 "ab"
3 "ab"
4 "AB"
bool(true)
5 "ab"
