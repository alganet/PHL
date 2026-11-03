--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_bucket_append()/prepend() of a bucket already on the brigade moves it there instead of writing it twice
--FILE--
<?php
/* A bucket is one node of one brigade. php unlinks a bucket that is already
 * on a brigade before linking it again (bug35916), so appending or prepending
 * the same one a second time moves it to that end. This engine copied the
 * bucket's bytes each time, writing them twice. */
class BptFilter extends php_user_filter {
    public function filter($in, $out, &$consumed, $closing): int {
        while ($bptIn = stream_bucket_make_writeable($in)) {
            $consumed += $bptIn->datalen;
        }
        if ($consumed && !$closing) {
            $bptA = stream_bucket_new($this->stream, 'a');
            $bptB = stream_bucket_new($this->stream, 'b');
            $bptC = stream_bucket_new($this->stream, 'c');
            stream_bucket_append($out, $bptA);
            stream_bucket_append($out, $bptB);
            stream_bucket_append($out, $bptC);
            [$bptWhich, $bptHow] = $this->params;
            $bptHow === 'append' ? stream_bucket_append($out, $$bptWhich) : stream_bucket_prepend($out, $$bptWhich);
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('bpt', 'BptFilter');
foreach (['append', 'prepend'] as $bptHow) {
    foreach (['bptA', 'bptB', 'bptC'] as $bptWhich) {
        $bptH = fopen('php://memory', 'w+');
        stream_filter_append($bptH, 'bpt', STREAM_FILTER_WRITE, [$bptWhich, $bptHow]);
        fwrite($bptH, 'z');
        rewind($bptH);
        echo "$bptHow ", substr($bptWhich, 3), ": ", stream_get_contents($bptH), "\n";
        fclose($bptH);
    }
}
?>
--EXPECT--
append A: bca
append B: acb
append C: abc
prepend A: abc
prepend B: bac
prepend C: cab
