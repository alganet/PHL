--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows a failed file operation names php's errno, from php's Win32 error table
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die("skip Windows only: the Win32 error codes and their errno\n"); ?>
--FILE--
<?php
set_error_handler(function ($no, $str) { echo "  [$no] ", preg_replace('~phl_wo_\d+~', 'D', $str), "\n"; return true; });
$ops = [
    'copy dir'         => fn() => copy('dir', 'c'),
    'copy missing'     => fn() => copy('nope', 'c'),
    'copy onto dir'    => fn() => copy('f', 'dir'),
    'copy into nodir'  => fn() => copy('f', 'nodir/x'),
    'unlink dir'       => fn() => unlink('dir'),
    'unlink missing'   => fn() => unlink('nope'),
    'rmdir file'       => fn() => rmdir('f'),
    'rmdir full'       => fn() => rmdir('dir'),
    'rmdir missing'    => fn() => rmdir('nope'),
    'mkdir existing'   => fn() => mkdir('dir'),
    'mkdir over file'  => fn() => mkdir('f'),
    'mkdir nested'     => fn() => mkdir('a/b/c'),
    'fopen dir w'      => fn() => fopen('dir', 'w'),
    'fopen x existing' => fn() => fopen('f', 'xb'),
    'fopen bad mode'   => fn() => fopen('f', 'q'),
    'fpc onto dir'     => fn() => file_put_contents('dir', 'x'),
    'touch nodir'      => fn() => touch('nodir/x'),
    'chmod missing'    => fn() => chmod('nope', 0644),
    'chmod 0400'       => fn() => [chmod('f', 0400), decoct(fileperms('f') & 0777), chmod('f', 0666)],
    'filesize missing' => fn() => filesize('nope'),
    'file missing'     => fn() => file('nope'),
    'opendir file'     => fn() => opendir('f'),
    'scandir missing'  => fn() => scandir('nope'),
];
foreach ($ops as $name => $op) {
    $d = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'phl_wo_' . getmypid();
    @mkdir($d); chdir($d);
    file_put_contents('f', 'F'); @mkdir('dir'); file_put_contents('dir/a', '1');
    echo "$name: ";
    $r = $op();
    echo json_encode(is_resource($r) ? 'resource' : $r), "\n";
    if (is_resource($r)) { fclose($r); }
    chdir(sys_get_temp_dir());
    @chmod("$d/f", 0666);
    $it = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($d, FilesystemIterator::SKIP_DOTS), RecursiveIteratorIterator::CHILD_FIRST);
    foreach ($it as $p) { $p->isDir() ? rmdir($p->getPathname()) : unlink($p->getPathname()); }
    rmdir($d);
}
--EXPECT--
copy dir:   [2] copy(): The first argument to copy() function cannot be a directory
false
copy missing:   [2] copy(nope): Failed to open stream: No such file or directory
false
copy onto dir:   [2] copy(): The second argument to copy() function cannot be a directory
false
copy into nodir:   [2] copy(nodir/x): Failed to open stream: No such file or directory
false
unlink dir:   [2] unlink(dir): Is a directory
false
unlink missing:   [2] unlink(nope): No such file or directory
false
rmdir file:   [2] rmdir(f): Not a directory
false
rmdir full:   [2] rmdir(dir): Directory not empty
false
rmdir missing:   [2] rmdir(nope): No such file or directory
false
mkdir existing:   [2] mkdir(): File exists
false
mkdir over file:   [2] mkdir(): File exists
false
mkdir nested:   [2] mkdir(): No such file or directory
false
fopen dir w:   [2] fopen(dir): Failed to open stream: Permission denied
false
fopen x existing:   [2] fopen(f): Failed to open stream: File exists
false
fopen bad mode:   [2] fopen(f): Failed to open stream: `q' is not a valid mode for fopen
false
fpc onto dir:   [2] file_put_contents(dir): Failed to open stream: Permission denied
false
touch nodir:   [2] touch(): Unable to create file nodir/x because No such file or directory
false
chmod missing:   [2] chmod(): No such file or directory
false
chmod 0400: [true,"444",true]
filesize missing:   [2] filesize(): stat failed for nope
false
file missing:   [2] file(nope): Failed to open stream: No such file or directory
false
opendir file:   [2] opendir(f): The directory name is inval (code: 267)
  [2] opendir(f): Failed to open directory: No such file or directory
false
scandir missing:   [2] scandir(nope): The system cannot find the file specifi (code: 2)
  [2] scandir(nope): Failed to open directory: No such file or directory
  [2] scandir(): (errno 2): No such file or directory
false
