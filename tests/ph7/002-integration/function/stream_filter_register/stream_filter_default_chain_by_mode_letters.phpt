--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_filter_append() picks the default chain by the letters the mode contains
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phl_filter_mode_' . getmypid();
foreach (['x', 'c', 'x+', 'c+', 'rb', 'wb', 'ab', 'r+'] as $i => $m) {
    @unlink("$d$i");
    if ($m[0] == 'r') file_put_contents("$d$i", 'q');
    $h = fopen("$d$i", $m);
    $f = stream_filter_append($h, 'string.toupper');
    echo $m, ' ', var_export($f !== false, true), "\n";
    fclose($h);
    @unlink("$d$i");
}
--EXPECTF--
x false
c false
x+ true
c+ true
rb true
wb true
ab true
r+ true
