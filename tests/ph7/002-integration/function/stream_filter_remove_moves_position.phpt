--TEST--
The bytes a write filter flushes when it is removed move the stream's position
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--EXTENSIONS--
zlib
--FILE--
<?php
$f = fopen("php://memory", "w+b");
$z = stream_filter_append($f, "zlib.deflate", STREAM_FILTER_WRITE, 6);
var_dump(fwrite($f, "Testing"), ftell($f));
var_dump(stream_filter_remove($z), ftell($f));
fseek($f, 0);
var_dump(strlen(fread($f, 1024)));
$g = fopen("php://memory", "w+b");
$y = stream_filter_append($g, "string.toupper", STREAM_FILTER_WRITE);
fwrite($g, "abc");
var_dump(ftell($g));
stream_filter_remove($y);
var_dump(ftell($g));
?>
--EXPECT--
int(7)
int(0)
bool(true)
int(9)
int(9)
int(3)
int(3)
