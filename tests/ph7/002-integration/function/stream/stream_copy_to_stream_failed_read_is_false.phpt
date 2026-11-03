--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_copy_to_stream() answers false for any read that failed, whatever was copied first
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's copy loop ends at the first read that answers nothing; a read that
 * FAILED -- a userland stream_read() answering false, a read filter's
 * PSFS_ERR_FATAL -- makes the whole copy false, even after bytes went across.
 * An empty or null answer is only the end. */
class Feed {
    public $context;
    public static $answers = [];
    function stream_open($p, $m, $o, &$op) { return true; }
    function stream_read($n) { return array_shift(self::$answers); }
    function stream_eof() { return !self::$answers; }
}
stream_wrapper_register('feed', 'Feed');
foreach ([[false], ['ab', false], ['ab', null], ['ab', ''], ['ab']] as $answers) {
    Feed::$answers = $answers;
    $dst = fopen('php://memory', 'w+');
    echo json_encode($answers), ': ';
    var_dump(stream_copy_to_stream(fopen('feed://x', 'r'), $dst));
    rewind($dst);
    echo '  copied: ', json_encode(stream_get_contents($dst)), "\n";
}
class Refuse extends php_user_filter {
    public function filter($in, $out, &$consumed, $closing): int { return PSFS_ERR_FATAL; }
}
stream_filter_register('refuse', Refuse::class);
$src = fopen('php://memory', 'r+');
fwrite($src, 'data');
rewind($src);
stream_filter_append($src, 'refuse', STREAM_FILTER_READ);
echo "refused: "; var_dump(stream_copy_to_stream($src, fopen('php://memory', 'w')));
--EXPECTF--
[false]: bool(false)
  copied: ""
["ab",false]: bool(false)
  copied: "ab"
["ab",null]: int(2)
  copied: "ab"
["ab",""]: int(2)
  copied: "ab"
["ab"]: int(2)
  copied: "ab"
refused: 
Warning: stream_copy_to_stream(): Unprocessed filter buckets remaining on input brigade in %s on line 30
bool(false)
