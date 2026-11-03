--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The stat family refuses a path with a NUL byte instead of reading the part before it
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$dir = sys_get_temp_dir();
$file = __FILE__;
foreach (['filegroup', 'fileinode', 'fileowner', 'fileperms', 'filesize', 'filemtime', 'fileatime', 'filectime', 'filetype', 'stat', 'lstat',
          'is_dir', 'is_file', 'is_link', 'file_exists', 'is_readable', 'is_writable', 'is_executable'] as $f) {
    echo $f, ': ';
    var_dump($f("$dir\0suffix"), $f("$file\0.txt"));
}
--EXPECTF--
filegroup: 
Warning: filegroup(): Filename contains null byte in %s on line 7

Warning: filegroup(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
fileinode: 
Warning: fileinode(): Filename contains null byte in %s on line 7

Warning: fileinode(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
fileowner: 
Warning: fileowner(): Filename contains null byte in %s on line 7

Warning: fileowner(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
fileperms: 
Warning: fileperms(): Filename contains null byte in %s on line 7

Warning: fileperms(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
filesize: 
Warning: filesize(): Filename contains null byte in %s on line 7

Warning: filesize(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
filemtime: 
Warning: filemtime(): Filename contains null byte in %s on line 7

Warning: filemtime(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
fileatime: 
Warning: fileatime(): Filename contains null byte in %s on line 7

Warning: fileatime(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
filectime: 
Warning: filectime(): Filename contains null byte in %s on line 7

Warning: filectime(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
filetype: 
Warning: filetype(): Filename contains null byte in %s on line 7

Warning: filetype(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
stat: 
Warning: stat(): Filename contains null byte in %s on line 7

Warning: stat(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
lstat: 
Warning: lstat(): Filename contains null byte in %s on line 7

Warning: lstat(): Filename contains null byte in %s on line 7
bool(false)
bool(false)
is_dir: bool(false)
bool(false)
is_file: bool(false)
bool(false)
is_link: bool(false)
bool(false)
file_exists: bool(false)
bool(false)
is_readable: bool(false)
bool(false)
is_writable: bool(false)
bool(false)
is_executable: bool(false)
bool(false)
