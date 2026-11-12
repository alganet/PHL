--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_resources() lists the stream an SplFileObject holds
--DESCRIPTION--
php registers the stream SplFileObject opens, so get_resources() lists it
while the object holds it -- the same stream: a seek through the listed
resource moves the object, and the object's seek moves the resource -- and
drops it with the object. Here the stream took its number but was never
registered, so the list missed it.
--FILE--
<?php
$before = array_keys(get_resources('stream'));
$f = new SplFileObject(__FILE__);
$new = array_values(array_diff(array_keys(get_resources('stream')), $before));
var_dump(count($new));
$res = get_resources('stream')[$new[0]];
var_dump(get_resource_type($res));
// the listed resource IS the object's stream: the two share one position
fseek($res, 5);
var_dump($f->ftell());
$f->fseek(9);
var_dump(ftell($res));
unset($res, $f);
var_dump(array_values(array_diff(array_keys(get_resources('stream')), $before)));
--EXPECT--
int(1)
string(6) "stream"
int(5)
int(9)
array(0) {
}
