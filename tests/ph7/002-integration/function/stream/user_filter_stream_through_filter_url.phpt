--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland filter reached through php://filter sees the stream it is filtering as $this->stream
--FILE--
<?php
class Upper extends php_user_filter {
    public static $kept = [];
    public function filter($in, $out, &$consumed, $closing): int {
        echo "stream: ", get_resource_type($this->stream), ", eof: ", var_export(feof($this->stream), true), "\n";
        self::$kept[] = $this->stream;
        while ($bucket = stream_bucket_make_writeable($in)) {
            $consumed += $bucket->datalen;
            stream_bucket_append($out, stream_bucket_new($this->stream, strtoupper($bucket->data)));
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('upper', 'Upper');
$path = sys_get_temp_dir() . '/phl_user_filter_url_' . getmypid() . '.txt';
file_put_contents($path, "abc\n");

$fp = fopen("php://filter/read=upper/resource=$path", 'r');
echo fread($fp, 10);
var_dump(Upper::$kept[0] === $fp);
fclose($fp);
echo "kept after fclose: ", get_resource_type(Upper::$kept[0]), "\n";
Upper::$kept = [];

echo file_get_contents("php://filter/read=upper/resource=$path");
echo "kept after read: ", get_resource_type(Upper::$kept[0]), "\n";
Upper::$kept = [];

file_put_contents("php://filter/write=upper/resource=$path", "xyz\n");
echo file_get_contents($path);
Upper::$kept = [];

file_put_contents($path, '<?php echo "included", chr(10);');
include "php://filter/read=upper/resource=$path";
unlink($path);
--EXPECT--
stream: stream, eof: false
stream: stream, eof: false
ABC
bool(true)
kept after fclose: Unknown
stream: stream, eof: false
stream: stream, eof: false
ABC
kept after read: Unknown
stream: stream, eof: false
stream: stream, eof: false
XYZ
stream: stream, eof: false
stream: stream, eof: false
INCLUDED
