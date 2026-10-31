--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
assert() is a built-in result in write context only when compiled out
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-assertwrite-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/t.php", "<?php\ntry { assert(true)[0] = 1; } catch (Error \$e) { echo get_class(\$e), ': ', \$e->getMessage(), \"\\n\"; }\n");
foreach (['1', '0', '-1'] as $mode) {
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d zend.assertions=' . $mode . ' '
        . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo "zend.assertions=$mode => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
zend.assertions=1 => [Error: Cannot use a scalar value as an array] 0
zend.assertions=0 => [Error: Cannot use a scalar value as an array] 0
zend.assertions=-1 => [Fatal error: Cannot use result of built-in function in write context @2|Stack trace:|#0 {main}] 255
