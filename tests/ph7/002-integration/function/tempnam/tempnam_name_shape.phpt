--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
tempnam() builds its name the way php does: basename of the prefix, then the random part
--FILE--
<?php
// tempnam() names a file the way php does: the prefix's basename cut at 63 bytes, then
// 13 base-32 characters and mkstemp's six (POSIX), or GetTempFileName's
// three characters, four hex digits and `.tmp` (Windows).
$d = sys_get_temp_dir();
foreach (['pre', '', 'x/y', str_repeat('L', 70), 'a.b', '..'] as $p) {
    $f = tempnam($d, $p);
    $b = basename($f);
    $ok = PHP_OS_FAMILY === 'Windows'
        ? preg_match('~^.{3}[0-9A-F]{4}\.tmp$~u', $b) === 1
        : preg_match('~^' . preg_quote(substr(basename($p), 0, 63), '~') . '[0-9a-v]{13}[A-Za-z0-9]{6}$~', $b) === 1;
    echo json_encode($p), ' => ', $ok ? 'php shape' : "unexpected: $b", ', exists ', var_export(is_file($f), true), "\n";
    unlink($f);
}
--EXPECT--
"pre" => php shape, exists true
"" => php shape, exists true
"x\/y" => php shape, exists true
"LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL" => php shape, exists true
"a.b" => php shape, exists true
".." => php shape, exists true
