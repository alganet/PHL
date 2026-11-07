--TEST--
stream_filter_remove() keeps a filter whose flush refuses, asking a user filter every time
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class refuse_filter extends php_user_filter {
    public static $calls = 0;
    function filter($in, $out, &$consumed, $closing): int {
        self::$calls++;
        while ($bucket = stream_bucket_make_writeable($in)) {
            $consumed += $bucket->datalen;
        }
        return PSFS_ERR_FATAL;
    }
}
stream_filter_register('refuse', 'refuse_filter');

echo "-- a refusing flush keeps the filter\n";
$s = fopen('php://memory', 'wb+');
fwrite($s, "42");
rewind($s);
$f = stream_filter_append($s, 'refuse');
var_dump(stream_get_contents($s));
var_dump(stream_filter_remove($f));
var_dump(refuse_filter::$calls);
var_dump(stream_filter_remove($f));
var_dump(refuse_filter::$calls);

echo "-- a refused write filter is asked again\n";
$w = fopen('php://memory', 'wb+');
$f = stream_filter_append($w, 'refuse', STREAM_FILTER_WRITE);
var_dump(fwrite($w, "abc"));
var_dump(stream_filter_remove($f));

echo "-- a converter reports a refusal once\n";
foreach (['convert.quoted-printable-decode' => "a=Z", 'convert.base64-decode' => "=abc"] as $name => $data) {
    $w = fopen('php://memory', 'wb+');
    $f = stream_filter_append($w, $name, STREAM_FILTER_WRITE);
    var_dump(fwrite($w, $data));
    var_dump(stream_filter_remove($f));
    fwrite($w, "ok");
    rewind($w);
    var_dump(stream_get_contents($w));
}
--EXPECTF--
-- a refusing flush keeps the filter
string(0) ""

Warning: stream_filter_remove(): Unable to flush filter, not removing in %s on line 20
bool(false)
int(2)

Warning: stream_filter_remove(): Unable to flush filter, not removing in %s on line 22
bool(false)
int(3)
-- a refused write filter is asked again
bool(false)

Warning: stream_filter_remove(): Unable to flush filter, not removing in %s on line 29
bool(false)
-- a converter reports a refusal once

Warning: fwrite(): Stream filter (convert.quoted-printable-decode): invalid byte sequence in %s on line 35
bool(false)
bool(true)
string(2) "ok"

Warning: fwrite(): Stream filter (convert.base64-decode): invalid byte sequence in %s on line 35
bool(false)
bool(true)
string(2) "ok"
