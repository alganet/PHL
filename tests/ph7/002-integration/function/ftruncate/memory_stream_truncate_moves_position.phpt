--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ftruncate() of a memory stream brings a position past the new end back to it
--FILE--
<?php
foreach (['php://memory', 'php://temp'] as $u) {
  $f = fopen($u, 'w+'); fwrite($f, 'Hello'); var_dump(ftruncate($f, 2), ftell($f)); fwrite($f, 'World'); rewind($f); var_dump(stream_get_contents($f));
  $f = fopen($u, 'w+'); fwrite($f, 'Hello'); fseek($f, 1); var_dump(ftruncate($f, 3), ftell($f)); fwrite($f, 'X'); rewind($f); var_dump(addslashes(stream_get_contents($f)));
  $f = fopen($u, 'w+'); fwrite($f, 'Hi'); var_dump(ftruncate($f, 5), ftell($f)); fwrite($f, 'Z'); rewind($f); var_dump(addslashes(stream_get_contents($f)));
}
--EXPECT--
bool(true)
int(5)
string(7) "HeWorld"
bool(true)
int(1)
string(3) "HXl"
bool(true)
int(2)
string(7) "HiZ\0\0"
bool(true)
int(5)
string(7) "HeWorld"
bool(true)
int(1)
string(3) "HXl"
bool(true)
int(2)
string(7) "HiZ\0\0"
