--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fopen() of a file:// url opens the local path it names, a Windows drive included
--FILE--
<?php
/* php's locate_url_wrapper keeps the slash before the path only when no drive
 * follows it, so on Windows file:///C:/x and file://localhost/C:/x open C:/x.
 * The stat family knew that; the openers did not. */
$f = __DIR__ . '/file_url_opens_drive_path.txt';
file_put_contents($f, "here\n");
$p = strtr($f, '\\', '/');
$abs = $p[0] === '/' ? $p : '/' . $p;
foreach (['file://' . $abs, 'file://localhost' . $abs] as $i => $url) {
    $h = fopen($url, 'r');
    echo $i, ': ', $h ? trim(fgets($h)) : 'false', ' ', var_export(file_get_contents($url), true),
        ' ', var_export(file_exists($url), true), "\n";
    if ($h) fclose($h);
}
unlink($f);
?>
--CLEAN--
<?php @unlink(__DIR__ . '/file_url_opens_drive_path.txt'); ?>
--EXPECT--
0: here 'here
' true
1: here 'here
' true
