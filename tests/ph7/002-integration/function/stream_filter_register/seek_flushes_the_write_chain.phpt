--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fseek() and rewind() flush a stream's write chain first, as fflush() does
--FILE--
<?php
/* php's _php_stream_seek runs a non-closing flush of the write chain before
 * the device moves, so a filter holding bytes back emits them where they were
 * written and a userland filter sees a filter() call with an empty brigade.
 * This engine moved the device and left the chain alone: the held bytes came
 * out later, at whatever place the stream had been moved to. */
class SfwHolder extends php_user_filter {
    private $sfwHeld = '';
    public function filter($in, $out, &$consumed, $closing): int {
        $sfwN = 0;
        while ($sfwB = stream_bucket_make_writeable($in)) {
            $consumed += $sfwB->datalen;
            $sfwN += $sfwB->datalen;
            $this->sfwHeld .= $sfwB->data;
        }
        echo "  filter($sfwN", $closing ? ", closing" : "", ")\n";
        /* hold everything until a flush (an empty call) or the close */
        if (($sfwN === 0 || $closing) && $this->sfwHeld !== '') {
            stream_bucket_append($out, stream_bucket_new($this->stream, strtoupper($this->sfwHeld)));
            $this->sfwHeld = '';
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('sfw', 'SfwHolder');
$sfwH = fopen('php://memory', 'w+');
stream_filter_append($sfwH, 'sfw', STREAM_FILTER_WRITE);
fwrite($sfwH, 'ab');
echo "fseek\n";
fseek($sfwH, 0, SEEK_END);
fwrite($sfwH, 'cd');
echo "rewind\n";
rewind($sfwH);
echo "read back: ", stream_get_contents($sfwH), "\n";
fwrite($sfwH, 'e');
echo "fflush\n";
fflush($sfwH);
echo "fclose\n";
fclose($sfwH);
?>
--EXPECT--
  filter(2)
fseek
  filter(0)
  filter(2)
rewind
  filter(0)
read back: ABCD
  filter(1)
fflush
  filter(0)
fclose
  filter(0, closing)
