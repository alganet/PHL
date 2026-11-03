--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Read filters: the closing pass comes with the read that raised the end, and feof() inside the filter sees it
--FILE--
<?php
/* php fills a filtered read buffer a chunk at a time and closes the chain on
 * the pass whose read left the end flag up: a userland stream's stream_eof()
 * answer, or php://temp, which raises it as soon as a read drains it. A plain
 * file and php://memory raise it only on the read that comes back empty, so
 * theirs is a separate, empty closing pass. Before filling, php hands out what
 * its buffer still holds, so a fread() loop's closing pass meets an empty
 * buffer and feof() on the filter's own stream is true there; bytes the chain
 * produced and nobody took are not an end. */
class RfcFilter extends php_user_filter {
    public function filter($in, $out, &$consumed, $closing): int {
        while ($rfcB = stream_bucket_make_writeable($in)) {
            $consumed += $rfcB->datalen;
            stream_bucket_append($out, $rfcB);
        }
        echo "  filter ", (int)$consumed, $closing ? " closing" : "", feof($this->stream) ? " eof" : "", "\n";
        return PSFS_PASS_ON;
    }
}
class RfcWrapper {
    public $context;
    private $rfcLeft = 10;
    function stream_open($path, $mode, $options, &$opened_path) { return true; }
    function stream_eof() { return $this->rfcLeft <= 0; }
    function stream_stat() { return []; }
    function stream_read($count) {
        $rfcN = min($count, $this->rfcLeft);
        $this->rfcLeft -= $rfcN;
        return str_repeat('w', $rfcN);
    }
}
stream_filter_register('rfc', 'RfcFilter');
stream_wrapper_register('rfcw', 'RfcWrapper');
$rfcFile = tempnam(sys_get_temp_dir(), 'rfc');
file_put_contents($rfcFile, str_repeat('p', 10));
$rfcOpeners = [
    'file' => fn() => fopen($rfcFile, 'r'),
    'memory' => function () { $m = fopen('php://memory', 'w+'); fwrite($m, str_repeat('m', 10)); rewind($m); return $m; },
    'temp' => function () { $m = fopen('php://temp', 'w+'); fwrite($m, str_repeat('t', 10)); rewind($m); return $m; },
    'userland' => fn() => fopen('rfcw://', 'r'),
];
foreach ($rfcOpeners as $rfcKind => $rfcOpen) {
    foreach (['stream_get_contents', 'fread', 'fgets'] as $rfcHow) {
        echo "$rfcKind, $rfcHow\n";
        $rfcH = $rfcOpen();
        stream_filter_append($rfcH, 'rfc', STREAM_FILTER_READ);
        $rfcGot = '';
        if ($rfcHow === 'stream_get_contents') {
            $rfcGot = stream_get_contents($rfcH);
        } elseif ($rfcHow === 'fread') {
            while (!feof($rfcH)) { $rfcGot .= fread($rfcH, 4); }
        } else {
            while (($rfcLine = fgets($rfcH)) !== false) { $rfcGot .= $rfcLine; }
        }
        echo "  got ", strlen($rfcGot), ", feof ", var_export(feof($rfcH), true), "\n";
        fclose($rfcH);
    }
}
unlink($rfcFile);
?>
--EXPECT--
file, stream_get_contents
  filter 10
  filter 0 closing
  got 10, feof true
file, fread
  filter 10
  filter 0 closing eof
  got 10, feof true
file, fgets
  filter 10
  filter 0 closing
  got 10, feof true
memory, stream_get_contents
  filter 10
  filter 0 closing
  got 10, feof true
memory, fread
  filter 10
  filter 0 closing eof
  got 10, feof true
memory, fgets
  filter 10
  filter 0 closing
  got 10, feof true
temp, stream_get_contents
  filter 10 closing eof
  got 10, feof true
temp, fread
  filter 10 closing eof
  got 10, feof true
temp, fgets
  filter 10 closing eof
  got 10, feof true
userland, stream_get_contents
  filter 10 closing eof
  got 10, feof true
userland, fread
  filter 10 closing eof
  got 10, feof true
userland, fgets
  filter 10 closing eof
  got 10, feof true
