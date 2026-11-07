--TEST--
A bucket whose data a filter unset() is refused when put back, as reading the typed property is
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class Unsetter extends php_user_filter {
    public static $append = false;
    public function filter($in, $out, &$consumed, bool $closing): int {
        while ($bucket = stream_bucket_make_writeable($in)) {
            unset($bucket->data);
            self::$append ? stream_bucket_append($out, $bucket) : stream_bucket_prepend($out, $bucket);
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register("unsetter", "Unsetter");
foreach ([false, true] as $append) {
    Unsetter::$append = $append;
    $fp = fopen("php://temp", "w+");
    fwrite($fp, str_repeat("A", 10));
    rewind($fp);
    stream_filter_append($fp, "unsetter");
    try {
        var_dump(stream_get_contents($fp));
    } catch (Throwable $e) {
        echo $e::class, ': ', $e->getMessage(), "\n";
    }
}
echo "DONE\n";
?>
--EXPECT--
Error: Typed property StreamBucket::$data must not be accessed before initialization
Error: Typed property StreamBucket::$data must not be accessed before initialization
DONE
