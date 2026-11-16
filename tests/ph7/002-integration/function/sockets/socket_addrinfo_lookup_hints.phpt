--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
socket_addrinfo_lookup() reads its hints in array order and refuses a bad key, type, range or family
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
$cases = [
    'empty'                 => [],
    'leading-numeric'       => ["ai_flags" => "3x"],
    'resource'              => ["ai_flags" => STDIN],
    'unknown key first'     => ["ai_bogus" => 1, "ai_flags" => new stdClass],
    'bad type first'        => ["ai_flags" => new stdClass, "ai_bogus" => 1],
    'float out of range'    => ["ai_flags" => 1e30],
    'INF'                   => ["ai_flags" => INF],
    'leading space'         => ["ai_flags" => " 3"],
    'trailing space'        => ["ai_flags" => "3 "],
    'empty string'          => ["ai_flags" => ""],
    'non-numeric string'    => ["ai_flags" => "abc"],
    'array'                 => ["ai_flags" => []],
    'string over INT_MAX'   => ["ai_flags" => "9999999999"],
    'negative'              => ["ai_flags" => -1],
    'socktype over INT_MAX' => ["ai_socktype" => 2147483648],
    'null'                  => ["ai_protocol" => null],
    'true'                  => ["ai_flags" => true],
    'family string'         => ["ai_family" => "2"],
    'family 0'              => ["ai_family" => 0],
    'family float'          => ["ai_family" => 2.0],
    'AF_UNIX'               => ["ai_family" => AF_UNIX],
    'int key'               => [0 => 1],
    'list'                  => [1],
    'trailing int key'      => ["ai_family" => AF_INET, 5 => 1],
    'stream over IPv4'      => ["ai_socktype" => SOCK_STREAM, "ai_family" => AF_INET],
];
foreach ($cases as $label => $h) {
    echo "$label:\n";
    try {
        $r = socket_addrinfo_lookup("127.0.0.1", "80", $h);
        echo "  ", is_array($r) ? "array" : var_export($r, true), "\n";
    } catch (Throwable $e) {
        echo "  ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
empty:
  array
leading-numeric:
  warning: A non-numeric value encountered
  array
resource:
  TypeError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be of type int, resource given
unknown key first:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) must only contain array keys "ai_flags", "ai_socktype", "ai_protocol", or "ai_family"
bad type first:
  TypeError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be of type int, stdClass given
float out of range:
  warning: The float 1.0E+30 is not representable as an int, cast occurred
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be between 0 and 2147483647
INF:
  warning: The float INF is not representable as an int, cast occurred
  array
leading space:
  array
trailing space:
  array
empty string:
  TypeError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be of type int, string given
non-numeric string:
  TypeError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be of type int, string given
array:
  TypeError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be of type int, array given
string over INT_MAX:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be between 0 and 2147483647
negative:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_flags" key must be between 0 and 2147483647
socktype over INT_MAX:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_socktype" key must be between 0 and 2147483647
null:
  array
true:
  array
family string:
  array
family 0:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_family" key must be AF_INET or AF_INET6
family float:
  array
AF_UNIX:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) "ai_family" key must be AF_INET or AF_INET6
int key:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) must only contain array keys "ai_flags", "ai_socktype", "ai_protocol", or "ai_family"
list:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) must only contain array keys "ai_flags", "ai_socktype", "ai_protocol", or "ai_family"
trailing int key:
  ValueError: socket_addrinfo_lookup(): Argument #3 ($hints) must only contain array keys "ai_flags", "ai_socktype", "ai_protocol", or "ai_family"
stream over IPv4:
  array
