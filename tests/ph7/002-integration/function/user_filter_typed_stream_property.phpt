--TEST--
A user filter whose typed $stream refuses the handle is not run, and the TypeError waits for the stream call
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class typed_filter {
    public $filtername;
    public $params;
    public int $stream = 1;
    function filter($in, $out, &$consumed, $closing): int {
        echo "never runs\n";
        return PSFS_PASS_ON;
    }
}
stream_filter_register('typed', 'typed_filter');

echo "-- a typed \$stream refuses the handle\n";
$fp = fopen('php://memory', 'w');
stream_filter_append($fp, 'typed');
try {
    var_dump(fwrite($fp, "data"));
} catch (TypeError $e) {
    echo $e::class, ": ", $e->getMessage(), "\n";
}
try {
    fclose($fp);
} catch (TypeError $e) {
    echo $e::class, ": ", $e->getMessage(), "\n";
}
unset($fp);

echo "done\n";
--EXPECTF--
-- a typed $stream refuses the handle

Warning: fwrite(): Unprocessed filter buckets remaining on input brigade in %s on line 17
TypeError: Cannot assign resource to property typed_filter::$stream of type int
TypeError: Cannot assign resource to property typed_filter::$stream of type int
done
