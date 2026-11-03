--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
FILE_USE_INCLUDE_PATH writes go to the file the include path resolves to, or else to the working directory
--FILE--
<?php
/* php resolves a USE_PATH name to a file that already EXISTS -- along the
 * include_path, then beside the executing script -- and opens that one, failing
 * there if it must; with nothing found it opens the name as written, in the
 * working directory. This engine opened each candidate for writing in turn, so
 * a new file landed in the first directory that would take it: an include_path
 * entry, or the script's own directory when none would (php 5.2's answer). */
$uipBase = sys_get_temp_dir() . '/phl_uip_' . getmypid();
foreach (['', '/cwd', '/inc'] as $uipSub) {
    @mkdir($uipBase . $uipSub);
}
chdir("$uipBase/cwd");
function uip_where(string $name): string {
    global $uipBase;
    $found = [];
    foreach (['cwd' => "$uipBase/cwd", 'inc' => "$uipBase/inc", 'script' => __DIR__] as $label => $dir) {
        if (file_exists("$dir/$name")) {
            $found[] = "$label=" . file_get_contents("$dir/$name");
            unlink("$dir/$name");
        }
    }
    return implode(' ', $found);
}
$uipScriptCopy = __DIR__ . '/uip_' . getmypid() . '_c.txt';
set_include_path("$uipBase/inc");
file_put_contents('a.txt', 'A', FILE_USE_INCLUDE_PATH);
echo "nothing exists: ", uip_where('a.txt'), "\n";
file_put_contents("$uipBase/inc/b.txt", 'old');
file_put_contents('b.txt', 'B', FILE_USE_INCLUDE_PATH);
echo "exists in the include dir: ", uip_where('b.txt'), "\n";
file_put_contents($uipScriptCopy, 'old');
file_put_contents(basename($uipScriptCopy), 'C', FILE_USE_INCLUDE_PATH);
echo "exists beside the script: ", uip_where(basename($uipScriptCopy)), "\n";
file_put_contents("$uipBase/inc/d.txt", 'old');
echo "'x' on the resolved file: ", var_export(@fopen('d.txt', 'x', true), true), ' ', uip_where('d.txt'), "\n";
$uipH = fopen('e.txt', 'a', true);
fwrite($uipH, 'E');
fclose($uipH);
echo "'a', nothing exists: ", uip_where('e.txt'), "\n";
set_include_path('no_such_dir');
file_put_contents('f.txt', 'F', FILE_USE_INCLUDE_PATH);
echo "include_path names nothing: ", uip_where('f.txt'), "\n";
set_include_path('');
file_put_contents('g.txt', 'G', FILE_USE_INCLUDE_PATH);
echo "empty include_path: ", uip_where('g.txt'), "\n";
chdir(__DIR__);
rmdir("$uipBase/cwd");
rmdir("$uipBase/inc");
rmdir($uipBase);
?>
--EXPECT--
nothing exists: cwd=A
exists in the include dir: inc=B
exists beside the script: script=C
'x' on the resolved file: false inc=old
'a', nothing exists: cwd=E
include_path names nothing: cwd=F
empty include_path: cwd=G
