--TEST--
rename() asks the source wrapper for a rename operation before comparing the two ends
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--EXTENSIONS--
zlib
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$gz = sys_get_temp_dir() . '/phl_zlib_rename_' . getmypid() . '.gz';
file_put_contents($gz, gzencode("payload"));
var_dump(rename("compress.zlib://$gz", $gz . '.moved'));
var_dump(file_exists($gz), file_exists($gz . '.moved'));
var_dump(rename("data://text/plain,abc", $gz . '.moved'));
var_dump(rename("php://memory", "php://temp"));
var_dump(rename("compress.zlib://$gz", "compress.zlib://$gz.moved"));
unlink($gz);
?>
--EXPECTF--
Warning: rename(): ZLIB wrapper does not support renaming in %s on line %d
bool(false)
bool(true)
bool(false)

Warning: rename(): RFC2397 wrapper does not support renaming in %s on line %d
bool(false)

Warning: rename(): PHP wrapper does not support renaming in %s on line %d
bool(false)

Warning: rename(): ZLIB wrapper does not support renaming in %s on line %d
bool(false)
