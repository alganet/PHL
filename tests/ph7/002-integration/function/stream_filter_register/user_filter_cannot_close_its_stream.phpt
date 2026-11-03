--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user filter cannot fclose() the stream it is filtering
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Closer extends php_user_filter {
    function filter($in, $out, &$consumed, $closing): int {
        while ($b = stream_bucket_make_writeable($in)) { $consumed += $b->datalen; stream_bucket_append($out, $b); }
        if (is_resource($this->stream)) {
            var_dump(fclose($this->stream));
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('closer', 'Closer');
$fp = fopen('php://memory', 'w+');
stream_filter_append($fp, 'closer', STREAM_FILTER_WRITE);
var_dump(fwrite($fp, "abc"));
var_dump(fwrite($fp, "def"));
var_dump(is_resource($fp));
var_dump(fclose($fp));
var_dump(is_resource($fp));
--EXPECTF--

Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 6
bool(false)
int(3)

Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 6
bool(false)
int(3)
bool(true)

Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 6
bool(false)
bool(true)
bool(false)
