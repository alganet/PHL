--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows a path ending in a dot or a space is refused by every open and every change, not by stat
--SKIPIF--
<?php if (PHP_OS_FAMILY !== "Windows") echo "skip Windows only"; ?>
--FILE--
<?php
// Windows drops a trailing dot or space and acts on another name, so php's
// ioutil refuses one ("Permission denied") before asking -- at every open and
// change. The stat questions still answer for the trimmed name; touch() stamps
// an existing file and refuses only a create; rename() and rmdir() screen a
// leading or trailing SPACE first, with their own reason.
$d = sys_get_temp_dir() . '\\phl_trailing_' . getmypid();
set_error_handler(function ($no, $msg) use ($d) {
    if (!(error_reporting() & $no)) return true;
    echo "  W ", str_replace($d, 'D', $msg), "\n";
    return true;
});
@mkdir($d);
$f = "$d\\f";
$ops = [
    'file_exists' => fn($p) => file_exists($p),
    'filesize'    => fn($p) => filesize($p),
    'get'         => fn($p) => file_get_contents($p),
    'fopen'       => fn($p) => is_resource(fopen($p, 'r')),
    'touch'       => fn($p) => touch($p),
    'touch new'   => fn($p) => touch(dirname($p) . '\\new' . substr($p, -1)),
    'chmod'       => fn($p) => chmod($p, 0644),
    'copy'        => fn($p) => copy($p, $p . '2'),
    'rename'      => fn($p) => rename($p, $p . '3'),
    'rename to'   => fn($p) => rename($f, $p),
    'unlink'      => fn($p) => unlink($p),
    'mkdir'       => fn($p) => mkdir($p . 'd.'),
    'rmdir'       => fn($p) => rmdir($p),
];
foreach (['.', ' '] as $s) {
    foreach ($ops as $name => $op) {
        file_put_contents($f, 'x');
        echo json_encode($s), " $name=";
        $r = $op($f . $s);
        echo json_encode($r), "\n";
    }
}
restore_error_handler();
foreach (glob("$d\\*") as $x) { @unlink($x); @rmdir($x); }
@rmdir($d);
?>
--EXPECT--
"." file_exists=true
"." filesize=1
"." get=  W file_get_contents(D\f.): Failed to open stream: Permission denied
false
"." fopen=  W fopen(D\f.): Failed to open stream: Permission denied
false
"." touch=true
"." touch new=  W touch(): Unable to create file D\new. because Permission denied
false
"." chmod=  W chmod(): Permission denied
false
"." copy=  W copy(D\f.): Failed to open stream: Permission denied
false
"." rename=  W rename(D\f.,D\f.3): Access is denied (code: 5)
false
"." rename to=  W rename(D\f,D\f.): Access is denied (code: 5)
false
"." unlink=  W unlink(D\f.): Permission denied
false
"." mkdir=  W mkdir(): Permission denied
false
"." rmdir=  W rmdir(D\f.): Permission denied
false
" " file_exists=true
" " filesize=1
" " get=  W file_get_contents(D\f ): Failed to open stream: Permission denied
false
" " fopen=  W fopen(D\f ): Failed to open stream: Permission denied
false
" " touch=true
" " touch new=  W touch(): Unable to create file D\new  because Permission denied
false
" " chmod=  W chmod(): Permission denied
false
" " copy=  W copy(D\f ): Failed to open stream: Permission denied
false
" " rename=  W rename(D\f ,D\f 3): The filename, directory name, or volume label syntax is incorrect (code: 123)
false
" " rename to=  W rename(D\f,D\f ): The filename, directory name, or volume label syntax is incorrect (code: 123)
false
" " unlink=  W unlink(D\f ): Permission denied
false
" " mkdir=  W mkdir(): Permission denied
false
" " rmdir=  W rmdir(D\f ): No such file or directory
false
