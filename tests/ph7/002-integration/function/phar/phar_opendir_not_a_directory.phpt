--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: opening a name that is no directory in an archive gives no reason of its own
--DESCRIPTION--
When the archive is there but the name inside it is a file, or nothing at
all, php's phar directory opener logs no message, so every door reports
the stream layer's default reason, `operation failed`. (scandir()'s second
warning prints whatever errno php's last call happened to leave, so it is
not pinned here.)
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharopendir-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
$p = new Phar("$d/a.phar"); $p['x.txt'] = 'hi'; $p['s/y.txt'] = 'yo'; unset($p);
$t = new PharData("$d/t.tar"); $t['x.txt'] = 'hi'; $t->addEmptyDir('e'); unset($t);
foreach (['a.phar/x.txt', 'a.phar/nope', 'a.phar/s/y.txt', 'a.phar/x.txt/', 't.tar/x.txt', 'a.phar/s', 't.tar/e'] as $s) {
    $u = "phar://$d/$s";
    echo "== $s\n";
    $h = opendir($u);
    echo "  opendir: ", $h ? 'ok' : 'false', "\n";
    if ($h) closedir($h);
    $o = dir($u);
    echo "  dir: ", $o ? 'ok' : 'false', "\n";
    if ($o) $o->close();
    foreach (['DirectoryIterator', 'FilesystemIterator', 'RecursiveDirectoryIterator'] as $c) {
        try { new $c($u); echo "  $c ok\n"; }
        catch (Throwable $e) { echo "  ", get_class($e), ": ", rel($e->getMessage()), "\n"; }
    }
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
== a.phar/x.txt
  [2] opendir(phar://D/a.phar/x.txt): Failed to open directory: operation failed
  opendir: false
  [2] dir(phar://D/a.phar/x.txt): Failed to open directory: operation failed
  dir: false
  UnexpectedValueException: DirectoryIterator::__construct(phar://D/a.phar/x.txt): Failed to open directory: operation failed
  UnexpectedValueException: FilesystemIterator::__construct(phar://D/a.phar/x.txt): Failed to open directory: operation failed
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/a.phar/x.txt): Failed to open directory: operation failed
== a.phar/nope
  [2] opendir(phar://D/a.phar/nope): Failed to open directory: operation failed
  opendir: false
  [2] dir(phar://D/a.phar/nope): Failed to open directory: operation failed
  dir: false
  UnexpectedValueException: DirectoryIterator::__construct(phar://D/a.phar/nope): Failed to open directory: operation failed
  UnexpectedValueException: FilesystemIterator::__construct(phar://D/a.phar/nope): Failed to open directory: operation failed
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/a.phar/nope): Failed to open directory: operation failed
== a.phar/s/y.txt
  [2] opendir(phar://D/a.phar/s/y.txt): Failed to open directory: operation failed
  opendir: false
  [2] dir(phar://D/a.phar/s/y.txt): Failed to open directory: operation failed
  dir: false
  UnexpectedValueException: DirectoryIterator::__construct(phar://D/a.phar/s/y.txt): Failed to open directory: operation failed
  UnexpectedValueException: FilesystemIterator::__construct(phar://D/a.phar/s/y.txt): Failed to open directory: operation failed
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/a.phar/s/y.txt): Failed to open directory: operation failed
== a.phar/x.txt/
  [2] opendir(phar://D/a.phar/x.txt/): Failed to open directory: operation failed
  opendir: false
  [2] dir(phar://D/a.phar/x.txt/): Failed to open directory: operation failed
  dir: false
  UnexpectedValueException: DirectoryIterator::__construct(phar://D/a.phar/x.txt/): Failed to open directory: operation failed
  UnexpectedValueException: FilesystemIterator::__construct(phar://D/a.phar/x.txt/): Failed to open directory: operation failed
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/a.phar/x.txt/): Failed to open directory: operation failed
== t.tar/x.txt
  [2] opendir(phar://D/t.tar/x.txt): Failed to open directory: operation failed
  opendir: false
  [2] dir(phar://D/t.tar/x.txt): Failed to open directory: operation failed
  dir: false
  UnexpectedValueException: DirectoryIterator::__construct(phar://D/t.tar/x.txt): Failed to open directory: operation failed
  UnexpectedValueException: FilesystemIterator::__construct(phar://D/t.tar/x.txt): Failed to open directory: operation failed
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(phar://D/t.tar/x.txt): Failed to open directory: operation failed
== a.phar/s
  opendir: ok
  dir: ok
  DirectoryIterator ok
  FilesystemIterator ok
  RecursiveDirectoryIterator ok
== t.tar/e
  opendir: ok
  dir: ok
  DirectoryIterator ok
  FilesystemIterator ok
  RecursiveDirectoryIterator ok
