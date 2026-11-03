--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
popen() keeps the mode it was given in its meta data
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip POSIX shell commands'); ?>
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
foreach (['r', 'rb', 'br'] as $m) {
    $h = popen('echo hi', $m);
    echo $m, ' => ', stream_get_meta_data($h)['mode'], ' ';
    var_dump(stream_filter_append($h, 'string.toupper') !== false);
    echo trim(fread($h, 10)), "\n";
    pclose($h);
}
foreach (['w', 'wb', 'bw'] as $m) {
    $h = popen('cat > /dev/null', $m);
    echo $m, ' => ', stream_get_meta_data($h)['mode'], "\n";
    pclose($h);
}
--EXPECTF--
r => r bool(true)
HI
rb => rb bool(true)
HI
br => br bool(true)
HI
w => w
wb => wb
bw => bw
