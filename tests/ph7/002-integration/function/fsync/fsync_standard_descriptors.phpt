--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fsync() and fdatasync() sync php://stdout and php://stderr like the descriptors they are
--FILE--
<?php
/* Whether a standard descriptor CAN be synced depends on what it is (a file, a
 * pipe, a terminal), so only the shape of the answer is pinned: a bool, and none
 * of the "Can't fsync this stream!" every other php:// stream gets. */
$r = [];
foreach (['fsync', 'fdatasync'] as $fn) {
    foreach (['php://stdout', 'php://stderr', 'php://memory', 'php://temp', 'php://output'] as $u) {
        $h = fopen($u, 'w');
        $v = @$fn($h);
        $r[] = $fn . ' ' . $u . ' ' . get_debug_type($v) . ' ' . (error_get_last()['message'] ?? '-');
        error_clear_last();
    }
    $f = sys_get_temp_dir() . '/phl_fsync_' . getmypid();
    $h = fopen($f, 'w'); fwrite($h, 'x');
    $r[] = $fn . ' file ' . var_export($fn($h), true);
    fclose($h); unlink($f);
}
echo implode("\n", $r), "\n";
--EXPECT--
fsync php://stdout bool -
fsync php://stderr bool -
fsync php://memory bool fsync(): Can't fsync this stream!
fsync php://temp bool fsync(): Can't fsync this stream!
fsync php://output bool fsync(): Can't fsync this stream!
fsync file true
fdatasync php://stdout bool -
fdatasync php://stderr bool -
fdatasync php://memory bool fdatasync(): Can't fsync this stream!
fdatasync php://temp bool fdatasync(): Can't fsync this stream!
fdatasync php://output bool fdatasync(): Can't fsync this stream!
fdatasync file true
