--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper whose stream_open or dir_opendir throws raises no open warning of its own
--FILE--
<?php
/* php shows no wrapper error while an exception is pending: a wrapper whose
 * stream_open() or dir_opendir() THROWS leaves the script its exception and
 * nothing else -- no "Failed to open stream", no include warning, no require
 * Error, no SPL exception of the opener's own. The handler sees every
 * diagnostic, the @-silenced ones included. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class W {
  public $context;
  function stream_open($p, $m, $o, &$op) {
    if (str_contains($p, 'no')) return false;
    throw new Exception("stream_open $m");
  }
  function dir_opendir($p, $o) {
    if (str_contains($p, 'no')) return false;
    throw new Exception("dir_opendir");
  }
}
stream_wrapper_register('thr', 'W');
$cases = [
  'fopen' => fn() => fopen('thr://x', 'r'),
  '@fopen' => fn() => @fopen('thr://x', 'r'),
  'fopen w' => fn() => fopen('thr://x', 'w'),
  'file_get_contents' => fn() => file_get_contents('thr://x'),
  'file_put_contents' => fn() => file_put_contents('thr://x', 'a'),
  'file' => fn() => file('thr://x'),
  'readfile' => fn() => readfile('thr://x'),
  'opendir' => fn() => opendir('thr://x'),
  '@opendir' => fn() => @opendir('thr://x'),
  'dir' => fn() => dir('thr://x'),
  'include' => fn() => include 'thr://x',
  '@include' => fn() => @include 'thr://x',
  'include_once' => fn() => include_once 'thr://i',
  'require' => fn() => require 'thr://x',
  'require_once' => fn() => require_once 'thr://r',
  'DirectoryIterator' => fn() => new DirectoryIterator('thr://x'),
  'FilesystemIterator' => fn() => new FilesystemIterator('thr://x'),
  // a wrapper that DECLINES still gets php's warning
  'fopen declined' => fn() => fopen('thr://no', 'r'),
  'opendir declined' => fn() => opendir('thr://no'),
];
foreach ($cases as $k => $f) {
  echo "-- $k\n";
  try {
    var_dump($f());
  } catch (Throwable $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
  }
}
echo "done\n";
--EXPECT--
-- fopen
Exception: stream_open r
-- @fopen
Exception: stream_open r
-- fopen w
Exception: stream_open w
-- file_get_contents
Exception: stream_open rb
-- file_put_contents
Exception: stream_open wb
-- file
Exception: stream_open rb
-- readfile
Exception: stream_open rb
-- opendir
Exception: dir_opendir
-- @opendir
Exception: dir_opendir
-- dir
Exception: dir_opendir
-- include
Exception: stream_open rb
-- @include
Exception: stream_open rb
-- include_once
Exception: stream_open rb
-- require
Exception: stream_open rb
-- require_once
Exception: stream_open rb
-- DirectoryIterator
Exception: dir_opendir
-- FilesystemIterator
Exception: dir_opendir
-- fopen declined
  ERR[2] fopen(thr://no): Failed to open stream: "W::stream_open" call failed
bool(false)
-- opendir declined
  ERR[2] opendir(thr://no): Failed to open directory: "W::dir_opendir" call failed
bool(false)
done
