--TEST--
stream_bucket_new() takes a live stream first, so a freed stream's null handle is a TypeError
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
foreach ([null, 1, "x"] as $v) {
    try { stream_bucket_new($v, "x"); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
}
$f = fopen('php://memory', 'r'); fclose($f);
try { stream_bucket_new($f, "x"); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
$d = opendir('.');
try { var_dump(stream_bucket_new($d, "x")->data); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { stream_bucket_new(fopen('php://memory','r'), 5)->data; echo "ok\n"; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
class free_filter extends php_user_filter {
    function filter($in, $out, &$consumed, $closing): int {
        echo "filter closing=", json_encode($closing), " stream=", gettype($this->stream), "\n";
        if ($closing) {
            try { stream_bucket_new($this->stream, "x"); } catch (TypeError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register("free_filter", "free_filter");
function run() {
    $s = fopen("php://memory", "wb+");
    stream_filter_append($s, "free_filter", STREAM_FILTER_WRITE);
    echo "leaving\n";
}
run();
echo "done\n";
--EXPECT--
stream_bucket_new(): Argument #1 ($stream) must be of type resource, null given
stream_bucket_new(): Argument #1 ($stream) must be of type resource, int given
stream_bucket_new(): Argument #1 ($stream) must be of type resource, string given
stream_bucket_new(): Argument #1 ($stream) must be an open stream resource
string(1) "x"
ok
leaving
filter closing=true stream=NULL
TypeError: stream_bucket_new(): Argument #1 ($stream) must be of type resource, null given
done
