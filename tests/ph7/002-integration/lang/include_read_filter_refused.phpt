--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include whose read filter refused says only that the include failed
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Refuses extends php_user_filter {
    function filter($in, $out, &$consumed, $closing): int { return PSFS_ERR_FATAL; }
}
class TakesThenRefuses extends php_user_filter {
    function filter($in, $out, &$consumed, $closing): int {
        while ($bucket = stream_bucket_make_writeable($in)) {}
        return PSFS_ERR_FATAL;
    }
}
stream_filter_register('refuses', Refuses::class);
stream_filter_register('takes.then.refuses', TakesThenRefuses::class);
set_include_path('.');
$file = tempnam(sys_get_temp_dir(), 'inc');
file_put_contents($file, "<?php echo 'included';\n");
var_dump(include "php://filter/read=refuses/resource=$file");
var_dump(include "php://filter/read=takes.then.refuses/resource=$file");
try {
    require "php://filter/read=refuses/resource=$file";
} catch (Error $e) {
    echo get_class($e), "\n";
}
unlink($file);
--EXPECTF--

Warning: include(): Unprocessed filter buckets remaining on input brigade in %s on line 16

Warning: include(): Failed opening 'php://filter/read=refuses/resource=%s' for inclusion (include_path='.') in %s on line 16
bool(false)

Warning: include(): Failed opening 'php://filter/read=takes.then.refuses/resource=%s' for inclusion (include_path='.') in %s on line 17
bool(false)

Warning: require(): Unprocessed filter buckets remaining on input brigade in %s on line 19
Error
