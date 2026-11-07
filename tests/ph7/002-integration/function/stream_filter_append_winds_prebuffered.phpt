--TEST--
A read filter appended to a handle winds the bytes it already buffered through itself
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
    function filter($in, $out, &$consumed, $closing): int {
        echo "refuse_filter called\n";
        return PSFS_ERR_FATAL;
    }
    function onClose(): void { echo "refuse_filter closed\n"; }
}
class hold_filter extends php_user_filter {
    private $held = '';
    function filter($in, $out, &$consumed, $closing): int {
        while ($bucket = stream_bucket_make_writeable($in)) {
            $this->held .= $bucket->data;
            $consumed += $bucket->datalen;
        }
        if (!$closing) {
            return PSFS_FEED_ME;
        }
        if ($this->held !== '') {
            stream_bucket_append($out, stream_bucket_new($this->stream, "[" . $this->held . "]"));
            $this->held = '';
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('refuse', 'refuse_filter');
stream_filter_register('hold', 'hold_filter');

function buffered(string $data) {
    $s = fopen('php://memory', 'wb+');
    fwrite($s, ".\r\n$data");
    fseek($s, 0);
    var_dump(stream_get_line($s, 8192, "\r\n"));
    return $s;
}

foreach (['convert.base64-decode' => 'SGVsbG8=', 'string.toupper' => 'hello', 'hold' => 'abc'] as $name => $data) {
    echo "-- $name\n";
    $s = buffered($data);
    var_dump(is_resource(stream_filter_append($s, $name)));
    var_dump(ftell($s));
    var_dump(stream_get_contents($s));
    var_dump(ftell($s));
}

echo "-- refused\n";
$s = buffered('abc');
var_dump(stream_filter_append($s, 'refuse'));
var_dump(ftell($s), stream_get_contents($s));

echo "-- prepend leaves the buffer alone\n";
$s = buffered('abc');
var_dump(is_resource(stream_filter_prepend($s, 'string.toupper')));
var_dump(stream_get_contents($s));

echo "-- first filter keeps the position\n";
$s = fopen('php://memory', 'wb+');
fwrite($s, "abcdef");
fseek($s, 2);
stream_filter_append($s, 'string.toupper');
var_dump(ftell($s), stream_get_contents($s), ftell($s));
--EXPECTF--
-- convert.base64-decode
string(1) "."
bool(true)
int(3)
string(5) "Hello"
int(8)
-- string.toupper
string(1) "."
bool(true)
int(3)
string(5) "HELLO"
int(8)
-- hold
string(1) "."
bool(true)
int(3)
string(5) "[abc]"
int(8)
-- refused
string(1) "."
refuse_filter called

Warning: stream_filter_append(): Unprocessed filter buckets remaining on input brigade in %s on line 48

Warning: stream_filter_append(): Filter failed to process pre-buffered data in %s on line 48
refuse_filter closed
bool(false)
int(3)
string(3) "abc"
-- prepend leaves the buffer alone
string(1) "."
bool(true)
string(3) "abc"
-- first filter keeps the position
int(2)
string(4) "CDEF"
int(6)
