--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A resource converts to an array holding it
--FILE--
<?php
$fp = fopen('php://memory', 'r');
$cast = (array)$fp;
var_dump(count($cast), $cast[0] === $fp);
$a = [0, 1]; array_splice($a, 1, 0, $fp); var_dump(count($a), $a[1] === $fp);
$m = array_merge_recursive(['k' => $fp], ['k' => 1]); var_dump(count($m['k']));
$copy = $fp; settype($copy, 'array'); var_dump(count($copy), get_resource_type($copy[0]));
fclose($fp);
$closed = (array)$fp; var_dump(count($closed), get_resource_type($closed[0]));
var_dump((array)null);
--EXPECT--
int(1)
bool(true)
int(3)
bool(true)
int(2)
int(1)
string(6) "stream"
int(1)
string(7) "Unknown"
array(0) {
}
