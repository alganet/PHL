--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream_cast() answering no stream warns, and its TypeError becomes the previous of the refusal that follows
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class W {
    public $context;
    public static $rv;
    function stream_open($path, $mode, $options, &$opened) { return true; }
    function stream_eof() { return false; }
    function stream_cast($as) { return self::$rv; }
}
stream_wrapper_register('wrapx', 'W');
$fd = fopen('wrapx://x', 'r');
$closed = fopen('php://memory', 'r');
fclose($closed);
foreach (['a string' => 'foo', 'an int' => 5, 'a closed stream' => $closed, 'an array' => [1]] as $what => $v) {
    W::$rv = $v;
    $r = [$fd];
    $w = $e = null;
    echo "-- $what\n";
    try {
        var_dump(stream_select($r, $w, $e, 0));
    } catch (Throwable $x) {
        echo get_class($x), ': ', $x->getMessage(), "\n";
        $p = $x->getPrevious();
        echo '  previous ', $p ? get_class($p) . ': ' . $p->getMessage() : 'none', "\n";
    }
}
--EXPECTF--
-- a string

Warning: stream_select(): W::stream_cast must return a stream resource in %s on line 19

Warning: stream_select(): Cannot represent a stream of type user-space as a select()able descriptor in %s on line 19
ValueError: No stream arrays were passed
  previous TypeError: stream_select(): supplied argument is not a valid stream resource
-- an int

Warning: stream_select(): W::stream_cast must return a stream resource in %s on line 19

Warning: stream_select(): Cannot represent a stream of type user-space as a select()able descriptor in %s on line 19
ValueError: No stream arrays were passed
  previous TypeError: stream_select(): supplied argument is not a valid stream resource
-- a closed stream

Warning: stream_select(): W::stream_cast must return a stream resource in %s on line 19

Warning: stream_select(): Cannot represent a stream of type user-space as a select()able descriptor in %s on line 19
ValueError: No stream arrays were passed
  previous TypeError: stream_select(): supplied resource is not a valid stream resource
-- an array

Warning: stream_select(): W::stream_cast must return a stream resource in %s on line 19

Warning: stream_select(): Cannot represent a stream of type user-space as a select()able descriptor in %s on line 19
ValueError: No stream arrays were passed
  previous TypeError: stream_select(): supplied argument is not a valid stream resource
