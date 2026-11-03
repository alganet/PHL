--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A read filter answering PSFS_ERR_FATAL fails the read and ends the stream, on the closing pass too
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php fails the read and raises the end flag ("the stream is borked"). A
 * data: source is read in one short read, so the filter's only call is the
 * closing one -- and its refusal still fails the reader. */
class Refuse extends php_user_filter {
    public function filter($in, $out, &$consumed, $closing): int {
        echo "[filter", $closing ? " closing" : "", "]";
        return PSFS_ERR_FATAL;
    }
}
stream_filter_register('refuse', Refuse::class);
$s = fopen('php://memory', 'r+');
fwrite($s, 'some data');
rewind($s);
stream_filter_append($s, 'refuse', STREAM_FILTER_READ);
echo "fread: "; var_dump(fread($s, 4));
var_dump(feof($s));
echo "fread again: "; var_dump(fread($s, 4));
$u = 'php://filter/read=refuse/resource=data:,abc';
echo "file_get_contents: "; var_dump(file_get_contents($u));
echo "readfile: "; var_dump(readfile($u));
echo "file: "; var_dump(file($u));
--EXPECTF--
fread: [filter]
Warning: fread(): Unprocessed filter buckets remaining on input brigade in %s on line 16
bool(false)
bool(true)
fread again: string(0) ""
file_get_contents: [filter closing]
Warning: file_get_contents(): Unprocessed filter buckets remaining on input brigade in %s on line 20
string(0) ""
readfile: [filter closing]
Warning: readfile(): Unprocessed filter buckets remaining on input brigade in %s on line 21
int(-1)
file: [filter closing]
Warning: file(): Unprocessed filter buckets remaining on input brigade in %s on line 22
array(0) {
}
