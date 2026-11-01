--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream opened before its wrapper is unregistered keeps its wrapper
--FILE--
<?php
class Feed {
    public $context;
    private int $reads = 0;
    function stream_open($path, $mode, $options, &$opened) { return true; }
    function stream_read($count) { return $this->reads++ < 2 ? "ab" : ""; }
    function stream_eof() { return $this->reads >= 2; }
    function stream_stat() { return ['size' => 4]; }
    function stream_close() { echo "closed\n"; }
}
stream_wrapper_register('feed', 'Feed');
$stream = fopen('feed://items', 'r');
var_dump(stream_wrapper_unregister('feed'));
$meta = stream_get_meta_data($stream);
var_dump(get_class($meta['wrapper_data']), $meta['wrapper_type'], $meta['stream_type']);
var_dump(fread($stream, 10), feof($stream), fstat($stream)['size']);
fclose($stream);
var_dump(@fopen('feed://items', 'r'));
--EXPECT--
bool(true)
string(4) "Feed"
string(10) "user-space"
string(10) "user-space"
string(2) "ab"
bool(false)
int(4)
closed
bool(false)
