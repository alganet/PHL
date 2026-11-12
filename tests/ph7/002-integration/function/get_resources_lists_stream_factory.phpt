--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_resources() lists a registered userland wrapper as a "stream factory"
--DESCRIPTION--
php registers the wrapper class stream_wrapper_register() takes as a
resource of its own, a "stream factory": one count for the registration and
one for every stream or directory opened through it until that is closed.
get_resources() lists it while a count is left, a registration that fails
takes its number and lists nothing, and get_resources("stream factory") is a
valid filter. Here the number was taken and nothing was ever listed, and the
type name itself was a ValueError.
--FILE--
<?php
class W { public $context; function stream_open($p, $m, $o, &$x) { return true; } function stream_close() {} }
class N { public $context; function stream_open($p, $m, $o, &$x) { return false; } }
class D { public $context; function dir_opendir($p, $o) { return true; } function dir_readdir() { return false; } function dir_closedir() { return true; } }
$all = function ($l) {
    $r = get_resources(); ksort($r);
    echo $l, ": ", implode(",", array_map(fn($k, $v) => "$k=" . get_resource_type($v), array_keys($r), $r)), "\n";
};
$ids = fn() => '[' . implode(",", array_keys(get_resources("stream factory"))) . ']';
$all("start");
var_dump(stream_wrapper_register("aa", "W"));
$all("registered");
var_dump(@stream_wrapper_register("aa", "W"));
echo "a failed duplicate takes a number, lists nothing: ", $ids(), "\n";
stream_wrapper_unregister("aa");
echo "unregistered: ", $ids(), "\n";
stream_wrapper_register("bb", "W"); $f = fopen("bb://x", "r");
stream_wrapper_unregister("bb");
echo "an open stream holds it: ", $ids(), "\n";
fclose($f);
echo "until it closes: ", $ids(), "\n";
stream_wrapper_register("cc", "N"); @fopen("cc://x", "r"); stream_wrapper_unregister("cc");
echo "a failed open holds nothing: ", $ids(), "\n";
stream_wrapper_register("dd", "D"); $d = opendir("dd://x"); stream_wrapper_unregister("dd");
echo "an open directory holds it: ", $ids(), "\n";
closedir($d);
echo "until it closes: ", $ids(), "\n";
--EXPECT--
start: 1=stream,2=stream,3=stream
bool(true)
registered: 1=stream,2=stream,3=stream,4=stream factory
bool(false)
a failed duplicate takes a number, lists nothing: [4]
unregistered: []
an open stream holds it: [6]
until it closes: []
a failed open holds nothing: []
an open directory holds it: [10]
until it closes: []
