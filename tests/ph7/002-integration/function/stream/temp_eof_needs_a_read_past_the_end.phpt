--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php://temp and data: raise the end flag only on a read that asked past the end
--FILE--
<?php
/* php's temp stream reads its inner memory stream greedily: a read that asked
 * for more than was left goes back for the rest and meets the end, a read of
 * exactly what was left does not. data: is a temp stream too, so a filter on
 * it is handed the bytes as the CLOSING pass when the first read is short. */
class Seen extends php_user_filter {
    public function filter($in, $out, &$consumed, $closing): int {
        $n = 0;
        while ($b = stream_bucket_make_writeable($in)) { $n += $b->datalen; stream_bucket_append($out, $b); }
        echo "[$n", $closing ? " closing" : "", "]";
        return PSFS_PASS_ON;
    }
}
stream_filter_register('seen', Seen::class);
function open($u) {
    $s = fopen($u, 'r+');
    if ($u[0] == 'p') { fwrite($s, "abc"); rewind($s); }
    return $s;
}
foreach (['php://temp', 'data:,abc', 'php://memory'] as $u) {
    foreach ([3, 2, 100] as $n) {
        $s = open($u);
        echo "$u fread($n): ", fread($s, $n), " feof=", json_encode(feof($s)), "\n";
    }
    $s = open($u);
    stream_filter_append($s, 'seen', STREAM_FILTER_READ);
    echo "$u filtered: ", fread($s, 100), " feof=", json_encode(feof($s)), "\n";
}
echo "php://filter: ", file_get_contents('php://filter/read=seen/resource=data:,xy'), "\n";
--EXPECT--
php://temp fread(3): abc feof=false
php://temp fread(2): ab feof=false
php://temp fread(100): abc feof=true
php://temp filtered: [3 closing]abc feof=true
data:,abc fread(3): abc feof=false
data:,abc fread(2): ab feof=false
data:,abc fread(100): abc feof=true
data:,abc filtered: [3 closing]abc feof=true
php://memory fread(3): abc feof=false
php://memory fread(2): ab feof=false
php://memory fread(100): abc feof=true
php://memory filtered: [3][0 closing]abc feof=true
php://filter: [2 closing]xy
