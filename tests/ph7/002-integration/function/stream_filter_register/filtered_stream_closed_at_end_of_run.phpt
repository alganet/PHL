--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A filtered stream left open is closed when its last value goes or the run ends: the write chain flushes its tail and each filter gets onClose()
--FILE--
<?php
/* php closes every stream a request still holds when it ends (after the
 * shutdown functions and destructors), and a stream whose last value goes is
 * closed then and there. Either way a write chain flushes what it buffered --
 * base64's padding, zlib.deflate's last block -- and every filter gets its
 * closing filter() call (with $this->stream null, the stream being freed) and
 * onClose(). This engine never closed a filtered stream before the VM went:
 * the buffered tail was lost, and a file written through zlib.deflate without
 * fclose() stayed empty. The filter's own `stream` property also held the
 * stream alive, so dropping the last variable closed nothing. */
class FceFilter extends php_user_filter {
    public function filter($in, $out, &$consumed, $closing): int {
        while ($fceB = stream_bucket_make_writeable($in)) {
            $consumed += $fceB->datalen;
            stream_bucket_append($out, $fceB);
        }
        echo "  filter(", $this->filtername, $closing ? ", closing" : "", ") stream=", get_debug_type($this->stream), "\n";
        return PSFS_PASS_ON;
    }
    public function onClose(): void {
        echo "  onClose(", $this->filtername, ")\n";
    }
}
stream_filter_register('fce.*', 'FceFilter');

echo "fclose:\n";
$fceA = fopen('php://memory', 'w');
stream_filter_append($fceA, 'fce.a', STREAM_FILTER_WRITE);
fwrite($fceA, 'x');
fclose($fceA);

echo "last value dropped:\n";
$fceB = fopen('php://memory', 'w');
stream_filter_append($fceB, 'fce.b', STREAM_FILTER_WRITE);
fwrite($fceB, 'x');
unset($fceB);

echo "left open:\n";
$fceC = fopen('php://memory', 'w');
stream_filter_append($fceC, 'fce.c', STREAM_FILTER_WRITE);
$fceOut = fopen('php://output', 'w');
stream_filter_append($fceOut, 'convert.base64-encode', STREAM_FILTER_WRITE);
fwrite($fceOut, 'ab');
register_shutdown_function(function () { echo "\nshutdown function\n"; });
echo "end of script\n";
?>
--EXPECT--
fclose:
  filter(fce.a) stream=resource (stream)
  filter(fce.a, closing) stream=resource (stream)
  onClose(fce.a)
last value dropped:
  filter(fce.b) stream=resource (stream)
  filter(fce.b, closing) stream=null
  onClose(fce.b)
left open:
end of script

shutdown function
YWI=  filter(fce.c, closing) stream=null
  onClose(fce.c)
