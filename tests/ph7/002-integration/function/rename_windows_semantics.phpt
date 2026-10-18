--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows rename() replaces an existing file, and its failures carry the system message and code
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die("skip Windows only: MoveFileEx and its messages\n"); ?>
--FILE--
<?php
set_error_handler(function ($no, $str) { echo "  [$no] ", preg_replace('~phl_rn_\d+~', 'D', $str), "\n"; return true; });
$cases = [
    'file onto dir'      => ['f', 'dir'],
    'dir onto file'      => ['dir', 'f'],
    'missing source'     => ['nope', 'x'],
    'into missing path'  => ['f', 'nodir/b'],
    'file onto file'     => ['f', 'g'],
    'dir onto empty dir' => ['dir', 'empty'],
    'dir onto full dir'  => ['dir', 'full'],
    'file to new name'   => ['f', 'h'],
    'dir to new name'    => ['dir', 'newdir'],
];
foreach ($cases as $name => [$from, $to]) {
    $d = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'phl_rn_' . getmypid();
    @mkdir($d); chdir($d);
    file_put_contents('f', 'F'); file_put_contents('g', 'G');
    @mkdir('dir'); file_put_contents('dir/a', '1'); @mkdir('empty'); @mkdir('full'); file_put_contents('full/z', '1');
    echo "$name: ";
    $r = rename($from, $to);
    echo var_export($r, true), ' | ', implode(',', array_map(fn($e) => $e . (is_dir($e) ? '/' : ''), array_values(array_diff(scandir('.'), ['.', '..'])))), "\n";
    chdir(sys_get_temp_dir());
    $it = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($d, FilesystemIterator::SKIP_DOTS), RecursiveIteratorIterator::CHILD_FIRST);
    foreach ($it as $p) { $p->isDir() ? rmdir($p->getPathname()) : unlink($p->getPathname()); }
    rmdir($d);
}
--EXPECT--
file onto dir:   [2] rename(f,dir): Access is denied (code: 5)
false | dir/,empty/,f,full/,g
dir onto file: true | empty/,f/,full/,g
missing source:   [2] rename(nope,x): The system cannot find the file specified (code: 2)
false | dir/,empty/,f,full/,g
into missing path:   [2] rename(f,nodir/b): The system cannot find the path specified (code: 3)
false | dir/,empty/,f,full/,g
file onto file: true | dir/,empty/,full/,g
dir onto empty dir:   [2] rename(dir,empty): Access is denied (code: 5)
false | dir/,empty/,f,full/,g
dir onto full dir:   [2] rename(dir,full): Access is denied (code: 5)
false | dir/,empty/,f,full/,g
file to new name: true | dir/,empty/,full/,g,h
dir to new name: true | empty/,f,full/,g,newdir/
