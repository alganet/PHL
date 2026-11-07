--TEST--
gzopen(), gzfile() and readgzfile() bring the default context into being first, so the stream is php's resource number
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--EXTENSIONS--
zlib
--FILE--
<?php
$file = sys_get_temp_dir() . '/phl_gz_resource_numbers_' . getmypid() . '.gz';
$w = gzopen($file, 'w');
var_dump($w);
gzwrite($w, "hello\n");
gzclose($w);
var_dump(stream_context_get_default());
var_dump(@gzopen($file, 'r+'));
$r = gzopen($file, 'r');
var_dump($r);
gzclose($r);
var_dump(gzfile($file));
var_dump(fopen('php://memory', 'r'));
unlink($file);
--EXPECT--
resource(6) of type (stream)
resource(4) of type (stream-context)
bool(false)
resource(8) of type (stream)
array(1) {
  [0]=>
  string(6) "hello
"
}
resource(11) of type (stream)
