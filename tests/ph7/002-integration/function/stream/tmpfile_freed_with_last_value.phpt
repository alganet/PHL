--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A tmpfile() stream goes with its last value once it is closed, so making and dropping temporary files does not grow memory; closing still deletes the file, a copy still reads as a closed resource, and one left open stays until the end of the run
--FILE--
<?php
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 65536 ? 'grows' : 'flat';
}
echo 'closed: ', flat(function () { $f = tmpfile(); fwrite($f, 'x'); fclose($f); }), "\n";
echo 'dropped: ', flat(function () { $f = tmpfile(); fwrite($f, 'x'); }), "\n";
$f = tmpfile();
$path = stream_get_meta_data($f)['uri'];
$copy = $f;
fclose($f);
var_dump(file_exists($path), $copy, is_resource($copy));
$g = tmpfile();
$gpath = stream_get_meta_data($g)['uri'];
fwrite($g, 'kept');
$h = tmpfile();
$hpath = stream_get_meta_data($h)['uri'];
$h = null;
var_dump(file_exists($gpath), file_exists($hpath));
--EXPECTF--
closed: flat
dropped: flat
bool(false)
resource(%d) of type (Unknown)
bool(false)
bool(true)
bool(false)
