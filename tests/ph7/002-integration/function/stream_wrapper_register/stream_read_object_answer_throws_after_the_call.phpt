--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream_read() answer that cannot be a string is php's Error, thrown when the reading builtin returns
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php casts the answer the user-visible way; an object with no __toString()
 * fails the read with a pending Error, and the builtin calls no more userland
 * methods (no stream_eof(), no second stream_read()) before it returns and the
 * Error surfaces. The stream itself is fine afterwards. */
class Answers {
    public $context;
    public static $n = 0;
    function stream_open($p, $m, $o, &$op) { return true; }
    function stream_read($c) { echo "[read]"; return self::$n++ ? 'more' : new stdClass; }
    function stream_eof() { echo "[eof]"; return self::$n > 3; }
}
stream_wrapper_register('answers', 'Answers');
set_error_handler(function ($n, $s) { echo "handler: $s\n"; return true; });
$readers = [
    'fread' => fn($s) => fread($s, 10),
    'fgets' => fn($s) => fgets($s),
    'stream_get_contents' => fn($s) => stream_get_contents($s),
    'file_get_contents' => fn() => file_get_contents('answers://x'),
    'stream_copy_to_stream' => fn($s) => stream_copy_to_stream($s, fopen('php://memory', 'w')),
];
foreach ($readers as $name => $read) {
    Answers::$n = 0;
    $s = fopen('answers://x', 'r');
    echo "$name: ";
    try { var_dump($read($s)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
    echo "  then: "; var_dump(fread($s, 10));
}
--EXPECT--
fread: [read]Error: Object of class stdClass could not be converted to string
  then: [read][eof]string(4) "more"
fgets: [read]Error: Object of class stdClass could not be converted to string
  then: [read][eof]string(4) "more"
stream_get_contents: handler: stream_get_contents(): Answers::stream_stat is not implemented!
[read]Error: Object of class stdClass could not be converted to string
  then: [read][eof]string(4) "more"
file_get_contents: handler: file_get_contents(): Answers::stream_stat is not implemented!
[read]Error: Object of class stdClass could not be converted to string
  then: [read][eof]string(4) "more"
stream_copy_to_stream: [read]Error: Object of class stdClass could not be converted to string
  then: [read][eof]string(4) "more"
