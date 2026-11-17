--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
socket_set_option() reads a struct-valued option from an array or an object's properties, and holds SO_LINGER to an unsigned short
--SKIPIF--
<?php
if (!extension_loaded('sockets')) {
    die("skip this build has no ext/sockets\n");
}
--FILE--
<?php
set_error_handler(function (int $no, string $msg): bool {
    echo "  warning: $msg\n";
    return true;
});
$o = new stdClass; $o->sec = 1; $o->usec = 0;
$dyn = new stdClass; $dyn->l_onoff = 0; $dyn->l_linger = 0;
$s = socket_create(AF_INET, SOCK_STREAM, SOL_TCP);
$cases = [
    'stdClass empty'      => [SO_RCVTIMEO, new stdClass],
    'stdClass with keys'  => [SO_RCVTIMEO, $o],
    'sec is object'       => [SO_RCVTIMEO, ["sec" => new stdClass, "usec" => 0]],
    'usec string'         => [SO_RCVTIMEO, ["sec" => 1, "usec" => "aaaaa"]],
    'string value'        => [SO_RCVTIMEO, "not good"],
    'int value'           => [SO_SNDTIMEO, 5],
    'linger dynamic'      => [SO_LINGER, $dyn],
    'linger missing'      => [SO_LINGER, ["l_onoff" => 1]],
    'l_onoff too big'     => [SO_LINGER, ["l_onoff" => PHP_INT_MAX, "l_linger" => 1]],
    'l_linger too big'    => [SO_LINGER, ["l_onoff" => 1, "l_linger" => 65536]],
    'l_onoff negative'    => [SO_LINGER, ["l_onoff" => -1, "l_linger" => 1]],
    'linger at max'       => [SO_LINGER, ["l_onoff" => 65535, "l_linger" => 65535]],
    'linger strings'      => [SO_LINGER, ["l_onoff" => "1", "l_linger" => "2"]],
    'linger array field'  => [SO_LINGER, ["l_onoff" => "1", "l_linger" => []]],
];
foreach ($cases as $label => [$opt, $v]) {
    echo "$label:\n";
    try {
        var_dump(socket_set_option($s, SOL_SOCKET, $opt, $v));
    } catch (Throwable $e) {
        echo "  ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
$keep = ["sec" => "3", "usec" => "0"];
socket_set_option($s, SOL_SOCKET, SO_RCVTIMEO, $keep);
var_dump($keep);
--EXPECT--
stdClass empty:
  ValueError: socket_set_option(): Argument #4 ($value) must have key "sec"
stdClass with keys:
bool(true)
sec is object:
  warning: Object of class stdClass could not be converted to int
bool(true)
usec string:
bool(true)
string value:
  TypeError: socket_set_option(): Argument #4 ($value) must be of type array when argument #3 ($option) is SO_RCVTIMEO, string given
int value:
  TypeError: socket_set_option(): Argument #4 ($value) must be of type array when argument #3 ($option) is SO_SNDTIMEO, int given
linger dynamic:
bool(true)
linger missing:
  ValueError: socket_set_option(): Argument #4 ($value) must have key "l_linger"
l_onoff too big:
  ValueError: socket_set_option(): Argument #4 ($value) "l_onoff" must be between 0 and 65535
l_linger too big:
  ValueError: socket_set_option(): Argument #4 ($value) "l_linger" must be between 0 and 65535
l_onoff negative:
  ValueError: socket_set_option(): Argument #4 ($value) "l_onoff" must be between 0 and 65535
linger at max:
bool(true)
linger strings:
bool(true)
linger array field:
bool(true)
array(2) {
  ["sec"]=>
  string(1) "3"
  ["usec"]=>
  string(1) "0"
}
