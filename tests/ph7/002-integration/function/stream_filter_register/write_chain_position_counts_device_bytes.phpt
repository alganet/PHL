--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Through a write filter, ftell() counts the bytes that reached the device, not the bytes fwrite() was given
--FILE--
<?php
/* fwrite() answers the length it consumed, but php moves the position in
 * _php_stream_write_buffer, by what the chain actually wrote: base64 holds back
 * the bytes of an incomplete group, zlib.deflate writes nothing until a flush
 * emits its block. This engine moved the position by the input length. */
$wcpFile = tempnam(sys_get_temp_dir(), 'wcp');
foreach (['string.toupper', 'convert.base64-encode', 'zlib.deflate'] as $wcpFilter) {
    $wcpH = fopen($wcpFile, 'w+');
    stream_filter_append($wcpH, $wcpFilter, STREAM_FILTER_WRITE);
    $wcpWrote = fwrite($wcpH, str_repeat('ab', 10));
    $wcpTell = ftell($wcpH);
    fflush($wcpH);
    echo str_pad($wcpFilter, 22), "fwrite=$wcpWrote ftell=$wcpTell after fflush=", ftell($wcpH);
    fclose($wcpH);
    clearstatcache();
    echo " file=", filesize($wcpFile), "\n";
}
unlink($wcpFile);
?>
--EXPECT--
string.toupper        fwrite=20 ftell=20 after fflush=20 file=20
convert.base64-encode fwrite=20 ftell=24 after fflush=24 file=28
zlib.deflate          fwrite=20 ftell=0 after fflush=11 file=13
