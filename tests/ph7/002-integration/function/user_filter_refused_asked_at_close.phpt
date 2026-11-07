--TEST--
A user filter that refused a write is still asked to flush at fclose()
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class refuse_filter extends php_user_filter {
    function filter($in, $out, &$consumed, $closing): int {
        echo "filter closing=", json_encode($closing), "\n";
        while ($b = stream_bucket_make_writeable($in)) {
            $consumed += $b->datalen;
        }
        return PSFS_ERR_FATAL;
    }
}
stream_filter_register('refuse', 'refuse_filter');

echo "-- a refused user filter is asked again at close\n";
$fp = fopen('php://memory', 'w');
stream_filter_append($fp, 'refuse');
var_dump(fwrite($fp, "data"));
fclose($fp);
echo "done\n";
--EXPECTF--
-- a refused user filter is asked again at close
filter closing=false
bool(false)
filter closing=true
done
